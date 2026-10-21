#include <qorelog/log-core.h>
#include <qorelog/log-backend.h>
#include "log-callback-backend.h"
#include <qorelog/file-backend.h>
#include "log-logger.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QEvent>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMessageLogger>
#include <QMessageLogContext>
#include <QMutexLocker>
#include <QQmlEngine>
#include <QThread>
#include <QUrl>
#include <QVariantMap>

LogCore::LogCore(QObject* parent) : QObject(parent) {}

LogCore* LogCore::instance()
{
    // Function-local static: one LogCore per process, living in this plugin .so.
    // Its members (registry, ring) are the single shared copies — not duplicated
    // into every static lib that touches logging (§2.1). As a QObject its thread
    // affinity is the first-constructing thread (the host/main thread — first
    // access is `import Log` during engine setup), which is where flushDeferred
    // and `logged()` must run.
    static LogCore core;
    return &core;
}

QtMessageHandler LogCore::s_prev = nullptr;
bool LogCore::s_installed = false;

// -----------------------------------------------------------------------------
// Per-session attribution (see setTrackOrigins in the header)

namespace {

// Whether tracking is on at all — read on every emitting thread, written on the
// main thread. The event origin below is per-thread because the filter only ever
// runs on the thread owning the event loop that delivers to a session engine; a
// Worker's records therefore carry no origin, which is correct (a worker is not
// a session).
QAtomicInt g_trackOrigins{0};
thread_local QString g_eventOrigin;

// The dynamic-property names the host writes. Deliberately plain properties:
// they are the whole reason nothing has to link this plugin to reach LogCore.
constexpr char kEngineOriginProp[] = "logOrigin";     // on a session's QQmlEngine
constexpr char kScopeOriginProp[]  = "logOriginScope"; // on qApp, around a direct call

// The qApp event filter: before each delivery, resolve the receiver's session
// and park it for the handler. Returns false always — it observes, never eats.
class OriginFilter : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override
    {
        Q_UNUSED(ev);
        // qmlEngine() is a QQmlData lookup on the receiver: null for every plain
        // QObject (host sockets, timers), the owning engine for anything a
        // session's document created. A null engine CLEARS the origin, which is
        // what keeps stickiness from leaking one session's records into another.
        const QQmlEngine* e = qmlEngine(obj);
        g_eventOrigin = e ? e->property(kEngineOriginProp).toString() : QString();
        return false;
    }
};

} // namespace

void LogCore::setTrackOrigins(bool on)
{
    g_trackOrigins.storeRelease(on ? 1 : 0);
    if (!on || m_originFilter)
        return;      // the filter is never uninstalled: g_trackOrigins gates it
    auto* app = QCoreApplication::instance();
    if (!app)
        return;
    m_originFilter = new OriginFilter(this);
    app->installEventFilter(m_originFilter);
}

bool LogCore::trackingOrigins()
{
    return g_trackOrigins.loadRelaxed() != 0;
}

QString LogCore::currentOrigin()
{
    if (!trackingOrigins())
        return QString();
    // A direct host→session call wins over the ambient event origin: it is the
    // narrower, explicitly-declared scope, and during it the last delivered
    // event says nothing about who is running.
    auto* app = QCoreApplication::instance();
    // Only the main thread may read the qApp scope: a dynamic property is a
    // plain QObject member, and the host writes it there. A worker's records
    // fall through to the (empty) per-thread event origin.
    if (app && QThread::currentThread() == app->thread()) {
        const QString scoped = app->property(kScopeOriginProp).toString();
        if (!scoped.isEmpty())
            return scoped;
    }
    return g_eventOrigin;
}

// -----------------------------------------------------------------------------
// Handler install + the handler itself

void LogCore::installOnce()
{
    if (s_installed)
        return;
    // qInstallMessageHandler returns the previously-installed handler (or the
    // default/nullptr). Guard against recursion exactly as repl.cpp's
    // captureHandler does: never chain back to ourselves.
    s_prev = qInstallMessageHandler(&LogCore::handler);
    s_installed = true;

    // Drain deferred backends on the way out (plan constraint §6.5): the queued
    // flushDeferred never fires if the loop stops before its turn. qApp exists
    // by now — installOnce runs from the singleton ctor, i.e. after the host
    // built its QCoreApplication. Direct connection: aboutToQuit is emitted on
    // the main thread, where instance() lives, so flushNow runs there.
    if (auto* app = QCoreApplication::instance())
        QObject::connect(app, &QCoreApplication::aboutToQuit,
                         instance(), &LogCore::flushNow);
}

void LogCore::handler(QtMsgType type, const QMessageLogContext& ctx,
                      const QString& msg)
{
    // History copy (the future LogView / on-exit-dump hub). The handler runs on
    // the EMITTING thread — for Worker logging that's the worker thread (quirk
    // #24) — so the ring append is mutex-guarded. Unlike EventTracker (quirk
    // #22) nothing here is per-thread: the handler slot is genuinely process-
    // global. The category is relabeled for the dispatch plane by
    // inferCategory(); the chain below still receives the ORIGINAL ctx, so host
    // stdout/stderr output is byte-identical.
    auto* core = instance();
    const QString file = QString::fromLatin1(ctx.file);
    const QString cat  = QString::fromLatin1(ctx.category);
    LogRecord rec{ type, core->inferCategory(cat, file), file, ctx.line, msg,
                   QDateTime::currentMSecsSinceEpoch(), currentOrigin() };
    core->append(rec);

    // Synchronous chain → the previous handler does the real stdout/stderr
    // write (qorejs: scriptMessageHandler; qoreml: its own). This is what keeps
    // existing scripts byte-identical and removes any exit-drain dependency.
    // Muted while a fullscreen consumer (a LogView Screen) owns the terminal:
    // a raw stderr write mid-frame corrupts the alt-screen (plan §7), so an app
    // showing a LogView calls Log.muteChain(true) and the records reach only the
    // ring / backends / LogView, not the terminal.
    if (s_prev && s_prev != &LogCore::handler && !core->m_muteChain.loadRelaxed())
        s_prev(type, ctx, msg);

    // Fan out to SYNCHRONOUS backends (FileBackend) AFTER the implicit stderr
    // chain — each applies its own filter and writes on this (emitting) thread.
    core->fanOut(rec);

    // Deferred backends (LogView/network) + the `logged()` change signal are
    // drained on the MAIN thread. Post one coalesced flushDeferred per turn:
    // testAndSet wins only if no flush is already queued, so a burst of logs
    // (or a Worker flood) collapses to a single main-thread event. flushDeferred
    // clears the flag before reading, so records arriving during a drain
    // re-arm it.
    if (core->m_flushScheduled.testAndSetOrdered(0, 1))
        QMetaObject::invokeMethod(core, &LogCore::flushDeferred,
                                  Qt::QueuedConnection);
}

void LogCore::append(const LogRecord& r)
{
    QMutexLocker lock(&m_ringMutex);
    if (m_ring.size() == kRingCapacity)
        m_ring.removeFirst();      // O(n) but cold path; revisit as a ring index if hot
    m_ring.append(r);
    ++m_totalAppended;             // absolute count for the deferred-flush cursor
}

QString LogCore::inferCategory(const QString& cat, const QString& file)
{
    // Only the QML default category is a candidate (see log-core.h). Anything
    // else — an explicit LoggingCategory, a C++ qC*, or JS-mode "default" —
    // already names itself and passes through. Relabel is display-only; the
    // level gate fired pre-handler on the original "qml" category.
    if (cat != QLatin1String("qml") || file.isEmpty())
        return cat;

    QMutexLocker lock(&m_ringMutex);   // m_fileCategory shares the ring lock (handler path)
    auto it = m_fileCategory.constFind(file);
    if (it != m_fileCategory.constEnd())
        return *it;

    // Only local file:// URLs carry a filesystem name. qrc:/, http:, etc. have
    // no meaningful basename → stay on "qml".
    QString derived;
    if (file.startsWith(u"file:")) {
        const QString base = QFileInfo(QUrl(file).path()).completeBaseName();
        if (!base.isEmpty())
            derived = base;
    }
    const QString eff = derived.isEmpty() ? cat : derived;
    m_fileCategory.insert(file, eff);
    return eff;
}

// Friendly level token matching the Logger method names (plan §4 naming skin).
QString logLevelLabel(QtMsgType t)
{
    switch (t) {
    case QtDebugMsg:    return QStringLiteral("dbg");
    case QtInfoMsg:     return QStringLiteral("inf");
    case QtWarningMsg:  return QStringLiteral("wrn");
    case QtCriticalMsg: return QStringLiteral("err");
    default:            return QStringLiteral("err");  // QtFatalMsg clamped (a log call never routes fatal)
    }
}

// The inverse. Long forms accepted too, so a record serialized by one host and
// injected into another survives whichever token the sender used. QtFatalMsg is
// NOT reachable — an injected "fatal" would abort the receiving process.
QtMsgType logTypeFromLabel(const QString& s, QtMsgType fallback)
{
    const QString l = s.toLower();
    if (l == QLatin1String("dbg") || l == QLatin1String("debug"))   return QtDebugMsg;
    if (l == QLatin1String("inf") || l == QLatin1String("info"))    return QtInfoMsg;
    if (l == QLatin1String("wrn") || l == QLatin1String("warn")
        || l == QLatin1String("warning"))                           return QtWarningMsg;
    if (l == QLatin1String("err") || l == QLatin1String("error")
        || l == QLatin1String("critical") || l == QLatin1String("fatal"))
        return QtCriticalMsg;
    return fallback;
}

QVariantMap logRecordToMap(const LogRecord& r)
{
    QVariantMap m;
    m.insert(QStringLiteral("level"),    logLevelLabel(r.type));
    m.insert(QStringLiteral("category"), r.category);
    m.insert(QStringLiteral("file"),     r.file);
    m.insert(QStringLiteral("line"),     r.line);
    m.insert(QStringLiteral("time"),     r.timestampMs);
    m.insert(QStringLiteral("msg"),      r.msg);
    // Only when set: a single-engine host (every host until one turns tracking
    // on) keeps the historical six-key shape byte-for-byte.
    if (!r.origin.isEmpty())
        m.insert(QStringLiteral("origin"), r.origin);
    return m;
}

LogRecord logRecordFromMap(const QVariantMap& m)
{
    LogRecord r;
    r.type        = logTypeFromLabel(m.value(QStringLiteral("level")).toString());
    r.category    = m.value(QStringLiteral("category")).toString();
    r.file        = m.value(QStringLiteral("file")).toString();
    r.line        = m.value(QStringLiteral("line")).toInt();
    r.msg         = m.value(QStringLiteral("msg")).toString();
    r.timestampMs = m.value(QStringLiteral("time")).toLongLong();
    r.origin      = m.value(QStringLiteral("origin")).toString();
    return r;
}

QVariantList LogCore::history()
{
    QVariantList out;
    QMutexLocker lock(&m_ringMutex);
    out.reserve(m_ring.size());
    for (const LogRecord& r : std::as_const(m_ring))
        out.append(logRecordToMap(r));
    return out;
}

void LogCore::inject(const LogRecord& in)
{
    LogRecord r = in;
    if (r.timestampMs == 0)
        r.timestampMs = QDateTime::currentMSecsSinceEpoch();
    append(r);

    // Same chain as handler(), with a synthesized context. QMessageLogContext
    // stores the char pointers verbatim (it never copies — cf. quirk #36's
    // QLoggingCategory), so the UTF-8 buffers must outlive the s_prev call;
    // they do, being locals of this scope.
    if (s_prev && s_prev != &LogCore::handler && !m_muteChain.loadRelaxed()) {
        const QByteArray cat  = r.category.toUtf8();
        const QByteArray file = r.file.toUtf8();
        QMessageLogContext ctx(file.isEmpty() ? nullptr : file.constData(), r.line,
                               nullptr, cat.isEmpty() ? nullptr : cat.constData());
        s_prev(r.type, ctx, r.msg);
    }

    fanOut(r);
    if (m_flushScheduled.testAndSetOrdered(0, 1))
        QMetaObject::invokeMethod(this, &LogCore::flushDeferred, Qt::QueuedConnection);
}

// -----------------------------------------------------------------------------
// Additional backends (plan §5.2)

void LogCore::addBackend(LogBackend* b)
{
    if (!b)
        return;
    // Take ownership HERE (not at the factory): a backend the caller creates
    // but never registers stays owned by JS and is GC'd, closing its file —
    // registration is what promotes it to process lifetime. Reparent only once
    // (a re-add is a no-op). setParent from another thread requires the target
    // have no thread affinity conflict; backends are created on the main/JS
    // thread and m_backendOwner lives there too.
    QMutexLocker lock(&m_backendMutex);
    if (m_backends.contains(b))
        return;
    if (b->parent() != &m_backendOwner)
        b->setParent(&m_backendOwner);
    m_backends.append(b);
}

void LogCore::removeBackend(LogBackend* b)
{
    if (!b)
        return;
    {
        QMutexLocker lock(&m_backendMutex);
        if (m_backends.removeOne(b) == false)
            return;                      // never registered here — not ours to delete
        // Out of the fan-out list — but a snapshot taken before this call may
        // still be iterating on another thread, unlocked (emitRecord can block).
        // deleteLater is not enough on its own: it only moves the delete to the
        // owner thread's next event, which can still land mid-iteration. Park
        // the pointer and let the last iteration out do the delete.
        if (m_fanOutDepth > 0) {
            m_retired.append(b);
            return;
        }
    }
    b->deleteLater();
}

// Snapshot + iteration bookkeeping. See m_fanOutDepth in the header.
QVector<LogBackend*> LogCore::beginFanOut()
{
    QMutexLocker lock(&m_backendMutex);
    ++m_fanOutDepth;
    return m_backends;
}

void LogCore::endFanOut()
{
    QVector<LogBackend*> dead;
    {
        QMutexLocker lock(&m_backendMutex);
        if (--m_fanOutDepth == 0)
            dead.swap(m_retired);        // last one out drops what was retired
    }
    for (LogBackend* b : std::as_const(dead))
        b->deleteLater();                // posted to the backend's own thread
}

LogBackend* LogCore::fileBackend(const QString& path)
{
    // NOT parented — the JS caller owns the returned object until addBackend()
    // promotes it to process lifetime. An unregistered FileBackend is thus
    // collectable (its QFile closes on destruction) rather than leaking an open
    // fd for the process lifetime.
    return new FileBackend(path);
}

LogBackend* LogCore::callbackBackend(const QJSValue& fn, QJSEngine* eng)
{
    // Unparented like fileBackend — addBackend() is what makes it permanent.
    return new CallbackBackend(fn, eng);
}

void LogCore::fanOut(const LogRecord& r)
{
    // Snapshot under the lock so an addBackend() during iteration (another
    // thread registering a backend) is safe; emitRecord runs unlocked (a
    // backend that logs would otherwise recurse on m_backendMutex). The
    // begin/end pair also holds off a concurrent removeBackend()'s delete.
    const QVector<LogBackend*> snap = beginFanOut();
    for (LogBackend* b : snap) {
        if (b->deferred())
            continue;              // drained on the main thread by flushNow()
        if (b->accepts(r))
            b->emitRecord(r);
    }
    endFanOut();
}

QVector<LogRecord> LogCore::snapshot()
{
    QMutexLocker lock(&m_ringMutex);
    return m_ring;
}

void LogCore::flushDeferred()
{
    // Release the coalescing slot BEFORE draining so a log arriving mid-drain
    // re-arms and posts a fresh flush (rather than being silently deferred to
    // the next unrelated log).
    m_flushScheduled.storeRelease(0);
    flushNow();
}

void LogCore::flushNow()
{
    // Gather the pending tail under the ring lock and advance the cursor. The
    // pending records are the newest m_ring entries (never evicted before a
    // drain, which runs every loop turn); clamp defensively in case a Worker
    // flood outran the drain past a full ring.
    QVector<LogRecord> pending;
    {
        QMutexLocker lock(&m_ringMutex);
        qint64 n = m_totalAppended - m_flushedTotal;
        if (n <= 0)
            return;
        if (n > m_ring.size())
            n = m_ring.size();
        pending = m_ring.mid(m_ring.size() - int(n));
        m_flushedTotal = m_totalAppended;
    }

    // Deferred backends, snapshotted like fanOut (unlocked emitRecord, and the
    // same delete hold-off). Runs on the main thread, so their emitRecord need
    // not be thread-safe.
    const QVector<LogBackend*> snap = beginFanOut();
    for (const LogRecord& r : std::as_const(pending)) {
        for (LogBackend* b : snap) {
            if (b->deferred() && b->accepts(r))
                b->emitRecord(r);
        }
    }
    endFanOut();

    emit logged();
}

// -----------------------------------------------------------------------------
// Category registry + logger cache

QLoggingCategory* LogCore::acquireCategory(const QString& name)
{
    auto it = m_categories.constFind(name);
    if (it != m_categories.constEnd())
        return *it;
    // QLoggingCategory stores the `const char*` name VERBATIM (no copy — Qt's
    // design assumes Q_LOGGING_CATEGORY's string-literal storage). Passing
    // name.toUtf8().constData() would dangle (temporary QByteArray freed at the
    // ';'), corrupting categoryName() and the handler's ctx.category. So the
    // UTF-8 is owned here for process lifetime: append to the QList, then take
    // constData() — the shared data buffer is stable even as the list reallocates
    // and moves the QByteArray handles (implicitly-shared, refcounted buffer).
    m_ownedCategoryNames.append(name.toUtf8());
    const char* namePtr = m_ownedCategoryNames.last().constData();
    auto* cat = new QLoggingCategory(namePtr);
    m_categories.insert(name, cat);
    return cat;
}

Logger* LogCore::logger(const QString& name)
{
    QMutexLocker lock(&m_registryMutex);   // serialize the cache/registry mutation
    auto it = m_loggers.constFind(name);
    if (it != m_loggers.constEnd())
        return *it;
    auto* log = new Logger(acquireCategory(name), &m_loggerOwner);
    m_loggers.insert(name, log);
    return log;
}

// -----------------------------------------------------------------------------
// Rule merging

void LogCore::setRules(const QString& line)
{
    QMutexLocker lock(&m_registryMutex);   // guards m_rules (shared with logger())
    // QLoggingCategory::setFilterRules REPLACES the active rule set rather than
    // stacking onto it (spike #3 #5), so we keep the accumulated set and re-apply
    // the whole thing each call. Merge by key: a repeated key overwrites.
    QHash<QString, QString> merged;
    for (const QString& e : std::as_const(m_rules)) {
        const int eq = e.indexOf(u'=');
        if (eq > 0)
            merged.insert(e.left(eq).trimmed(), e.mid(eq + 1).trimmed());
    }
    for (const QString& part : line.split(u';', Qt::SkipEmptyParts)) {
        const int eq = part.indexOf(u'=');
        if (eq > 0)
            merged.insert(part.left(eq).trimmed(), part.mid(eq + 1).trimmed());
    }

    QStringList out;
    for (auto it = merged.constBegin(); it != merged.constEnd(); ++it)
        out << it.key() + u'=' + it.value();
    m_rules = out;
    QLoggingCategory::setFilterRules(out.join(u'\n'));
}
