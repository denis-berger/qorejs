#include <qorelog/log-core.h>
#include <qorelog/log-backend.h>
#include <qorelog/file-backend.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QEvent>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMessageLogger>
#include <QMessageLogContext>
#include <QMutexLocker>
#include <QScopedValueRollback>
#include <QThread>
#include <QUrl>
#include <QVariantMap>

#include <atomic>

namespace QoreLog {

LogCore::LogCore(QObject* parent) : QObject(parent) {}

LogCore* LogCore::instance()
{
    // Thread affinity = first caller's thread, which must be the main thread
    // (flushDeferred and logged() run there).
    // Never destroyed: messages come until the process is gone, from the sockets of
    // its own backends too.
    static LogCore* const core = new LogCore;
    return core;
}

QtMessageHandler LogCore::s_prev = nullptr;
bool LogCore::s_installed = false;

// -----------------------------------------------------------------------------
// Per-session attribution

namespace {

QAtomicInt g_trackOrigins{0};
// Per-thread: only the event-loop thread delivering to sessions sets it, so
// Worker records correctly get no origin.
thread_local QString g_eventOrigin;
std::atomic<LogOriginResolver> g_originResolver{nullptr};

std::atomic<LogMisuseReporter> g_misuseReporter{nullptr};

// Plain dynamic properties, so nobody needs to link this library for them. The first is
// set by the host, the second (a QtMessageHandler) by installOnce().
constexpr char kScopeOriginProp[]  = "logOriginScope";
constexpr char kRecordOnlyProp[]   = "logRecordOnly";

// What this thread is doing for a backend: handing it `record`, or logging something
// about the backend itself (no record). What is logged meanwhile comes `via` it.
struct Delivery {
    const LogBackend* to = nullptr;
    const LogRecord* record = nullptr;
};
thread_local Delivery t_delivery;

// Inside the handler. Qt calls none for a message from there, it prints it on stderr.
thread_local bool t_handling = false;

QList<const LogBackend*> currentVia()
{
    QList<const LogBackend*> via;
    if (!t_delivery.to)
        return via;
    if (t_delivery.record)
        via = t_delivery.record->via;
    via.append(t_delivery.to);
    return via;
}

// What another process sends must not steer the terminal it is shown on.
QString withoutControls(QString s)
{
    for (QChar& c : s) {
        if (c.category() == QChar::Other_Control && c != u'\n' && c != u'\t')
            c = u'?';
    }
    return s;
}

class OriginFilter : public QObject {
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override
    {
        Q_UNUSED(ev);
        // Empty clears the origin, so stickiness can't leak across sessions.
        const LogOriginResolver resolve = g_originResolver.load(std::memory_order_acquire);
        g_eventOrigin = resolve ? resolve(obj) : QString();
        return false;
    }
};

} // namespace

void LogCore::setTrackOrigins(bool on)
{
    g_trackOrigins.storeRelease(on ? 1 : 0);
    if (!on || m_originFilter)
        return;      // never uninstalled; g_trackOrigins gates it
    auto* app = QCoreApplication::instance();
    if (!app)
        return;
    m_originFilter = new OriginFilter(this);
    app->installEventFilter(m_originFilter);
}

void LogCore::setOriginResolver(LogOriginResolver fn)
{
    g_originResolver.store(fn, std::memory_order_release);
}

bool LogCore::trackingOrigins()
{
    return g_trackOrigins.loadRelaxed() != 0;
}

QString LogCore::currentOrigin()
{
    // The variables of the thread are gone when the last messages come.
    if (!trackingOrigins() || QCoreApplication::closingDown())
        return QString();
    // The explicit scope of a direct host→session call beats the event origin.
    // qApp properties are only safe to read on the main thread.
    auto* app = QCoreApplication::instance();
    if (app && QThread::currentThread() == app->thread()) {
        const QString scoped = app->property(kScopeOriginProp).toString();
        if (!scoped.isEmpty())
            return scoped;
    }
    return g_eventOrigin;
}

// -----------------------------------------------------------------------------
// Handler

void LogCore::installOnce()
{
    if (s_installed)
        return;
    s_prev = qInstallMessageHandler(&LogCore::handler);
    s_installed = true;

    // A queued flushDeferred never runs once the loop has stopped.
    auto* app = QCoreApplication::instance();
    if (!app)
        return;
    QObject::connect(app, &QCoreApplication::aboutToQuit, instance(), &LogCore::finish);
    qAddPostRoutine([] {
        LogCore* const core = instance();
        if (core->m_finishBy.isForever())
            core->finish();
        else
            core->finishBackends();      // no second time to wait
    });
    // A handler installed on top of this one that draws on the terminal (a Tui
    // InlineRegion) must not pass messages on, they would be printed into its picture.
    // It takes this function, there when it is installed, and calls that instead.
    app->setProperty(kRecordOnlyProp,
                     QVariant::fromValue<QtMessageHandler>(&LogCore::recordOnly));
}

LogRecord LogCore::recordOf(QtMsgType type, const QMessageLogContext& ctx,
                            const QString& msg)
{
    const QString file = QString::fromUtf8(ctx.file);
    const QString cat  = QString::fromUtf8(ctx.category);
    return { type, instance()->inferCategory(cat, file), file, ctx.line, msg,
             QDateTime::currentMSecsSinceEpoch(), currentOrigin(), currentVia(), -1 };
}

void LogCore::handler(QtMsgType type, const QMessageLogContext& ctx,
                      const QString& msg)
{
    // Runs on the emitting thread. The chain gets the original ctx, so host
    // output is unchanged by category inference.
    auto* core = instance();
    LogRecord rec = recordOf(type, ctx, msg);
    core->append(rec);

    if (s_prev && s_prev != &LogCore::handler && !core->m_muteChain.loadRelaxed())
        s_prev(type, ctx, msg);

    const QScopedValueRollback<bool> handling(t_handling, true);
    core->fanOut(rec);
    core->scheduleFlush();
}

void LogCore::recordOnly(QtMsgType type, const QMessageLogContext& ctx,
                         const QString& msg)
{
    auto* core = instance();
    LogRecord rec = recordOf(type, ctx, msg);
    core->append(rec);
    const QScopedValueRollback<bool> handling(t_handling, true);
    core->fanOut(rec);
    core->scheduleFlush();
}

void LogCore::scheduleFlush()
{
    // One queued flush per burst, however many records or threads.
    if (!QCoreApplication::closingDown() && m_flushScheduled.testAndSetOrdered(0, 1))
        QMetaObject::invokeMethod(this, &LogCore::flushDeferred, Qt::QueuedConnection);
}

void LogCore::warnFrom(const LogBackend* b, const QString& what)
{
    if (t_handling) {
        // From the event loop, so that all handlers get it. `b` is only compared then.
        QMetaObject::invokeMethod(instance(), [b, what] { warnFrom(b, what); },
                                  Qt::QueuedConnection);
        return;
    }
    // While it handles a record, `via` counts on from that.
    const Delivery about = t_delivery.to == b ? t_delivery : Delivery{ b, nullptr };
    const QScopedValueRollback<Delivery> scope(t_delivery, about);
    qWarning("%s", qPrintable(what));
}

void LogCore::setMisuseReporter(LogMisuseReporter fn)
{
    g_misuseReporter.store(fn, std::memory_order_release);
}

void LogCore::misuse(const QObject* object, const QString& what)
{
    const LogMisuseReporter report = g_misuseReporter.load(std::memory_order_acquire);
    if (report)
        report(object, what);
    else
        qWarning("%s", qPrintable(what));
}

void LogCore::append(LogRecord& r)
{
    QMutexLocker lock(&m_ringMutex);
    r.seq = m_totalAppended++;
    if (m_ring.size() == kRingCapacity)
        m_ring.removeFirst();      // O(n); fine while cold
    m_ring.append(r);
}

QString LogCore::inferCategory(const QString& cat, const QString& file)
{
    if (cat != QLatin1String("qml") || file.isEmpty())
        return cat;

    QMutexLocker lock(&m_ringMutex);
    auto it = m_fileCategory.constFind(file);
    if (it != m_fileCategory.constEnd())
        return *it;

    // qrc:/, http: etc. have no useful basename → stay "qml".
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

QString logLevelLabel(QtMsgType t)
{
    switch (t) {
    case QtDebugMsg:    return QStringLiteral("dbg");
    case QtInfoMsg:     return QStringLiteral("inf");
    case QtWarningMsg:  return QStringLiteral("wrn");
    case QtCriticalMsg: return QStringLiteral("err");
    default:            return QStringLiteral("err");
    }
}

// Never returns QtFatalMsg: an injected "fatal" would abort this process.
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
    if (r.seq >= 0)
        m.insert(QStringLiteral("seq"),  r.seq);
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

QString logRecordToLine(const LogRecord& r)
{
    QString line = QStringLiteral("[%1] [%2] [%3] ")
                       .arg(QDateTime::fromMSecsSinceEpoch(r.timestampMs)
                                .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")),
                            logLevelLabel(r.type).toUpper(), r.category);
    line += r.msg;
    if (r.line > 0 && !r.file.isEmpty()) {
        const QString path = r.file.startsWith(u"file:") ? QUrl(r.file).path() : r.file;
        line += QStringLiteral("  @ %1:%2").arg(QFileInfo(path).fileName()).arg(r.line);
    }
    line.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    line.replace(u'\r', u'\n');
    line.replace(QStringLiteral("\n"), QStringLiteral("\n    "));
    return line;
}

QVariantList LogCore::history(qint64 from)
{
    QVariantList out;
    QMutexLocker lock(&m_ringMutex);
    const qint64 first = m_totalAppended - m_ring.size();
    const qsizetype start = qsizetype(qBound(qint64(0), from - first, qint64(m_ring.size())));
    out.reserve(m_ring.size() - start);
    for (qsizetype i = start; i < m_ring.size(); ++i)
        out.append(logRecordToMap(m_ring.at(i)));
    return out;
}

void LogCore::inject(const LogRecord& in)
{
    LogRecord r = in;
    if (r.timestampMs == 0)
        r.timestampMs = QDateTime::currentMSecsSinceEpoch();
    r.category = withoutControls(r.category);
    r.file = withoutControls(r.file);
    r.msg = withoutControls(r.msg);
    r.via = currentVia();
    append(r);

    // QMessageLogContext keeps the raw pointers: the buffers must outlive s_prev.
    if (s_prev && s_prev != &LogCore::handler && !m_muteChain.loadRelaxed()) {
        const QByteArray cat  = r.category.toUtf8();
        const QByteArray file = r.file.toUtf8();
        QMessageLogContext ctx(file.isEmpty() ? nullptr : file.constData(), r.line,
                               nullptr, cat.isEmpty() ? nullptr : cat.constData());
        s_prev(r.type, ctx, r.msg);
    }

    fanOut(r);
    scheduleFlush();
}

// -----------------------------------------------------------------------------
// Backends

void LogCore::addBackend(LogBackend* b)
{
    if (!b)
        return;
    // Ownership moves here, not at the factory: an unregistered backend stays
    // JS-owned and collectable. Before the lock: a warning of Qt would come back
    // here and wait for it.
    if (QThread::currentThread() == thread()) {
        if (b->parent() != &m_backendOwner)
            b->setParent(&m_backendOwner);
    } else if (b->thread() == QThread::currentThread()) {
        b->setParent(nullptr);
        b->moveToThread(thread());
    }
    QMutexLocker lock(&m_backendMutex);
    if (!m_backends.contains(b))
        m_backends.append(b);
}

void LogCore::removeBackend(LogBackend* b)
{
    if (!b)
        return;
    {
        QMutexLocker lock(&m_backendMutex);
        if (m_backends.removeOne(b) == false)
            return;                      // not ours to delete
        b->m_removed.storeRelaxed(1);    // a drain that goes on leaves it out
        // Another thread may still be iterating an unlocked snapshot holding
        // b; deleteLater alone could still land mid-iteration. The last
        // iteration out deletes it.
        if (m_fanOutDepth > 0) {
            m_retired.append(b);
            return;
        }
    }
    b->deleteLater();
}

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
            dead.swap(m_retired);
    }
    for (LogBackend* b : std::as_const(dead))
        b->deleteLater();
}

LogBackend* LogCore::fileBackend(const QString& path)
{
    // Unparented: until addBackend, an abandoned one is collected and closes its fd.
    return new FileBackend(path);
}

void LogCore::fanOut(const LogRecord& r)
{
    // emitRecord runs unlocked: it may block, and a backend that logs would
    // deadlock on m_backendMutex.
    const QVector<LogBackend*> snap = beginFanOut();
    for (LogBackend* b : snap) {
        if (!b->deferred())
            deliver(b, r);
    }
    endFanOut();
}

void LogCore::deliver(LogBackend* b, const LogRecord& r)
{
    if (b->m_removed.loadRelaxed() || r.via.contains(b) || !b->accepts(r))
        return;
    const QScopedValueRollback<Delivery> scope(t_delivery, Delivery{ b, &r });
    b->emitRecord(r);
}

QVector<LogRecord> LogCore::snapshot()
{
    QMutexLocker lock(&m_ringMutex);
    return m_ring;
}

void LogCore::flushDeferred()
{
    // Re-arm first, so a record logged mid-drain schedules its own flush.
    m_flushScheduled.storeRelease(0);
    flushNow();
}

void LogCore::flushNow()
{
    QVector<LogRecord> pending;
    {
        QMutexLocker lock(&m_ringMutex);
        qint64 n = m_totalAppended - m_flushedTotal;
        if (n <= 0)
            return;
        const qint64 lost = n - m_ring.size();   // a flood outran the drain
        if (lost > 0)
            n = m_ring.size();
        pending = m_ring.mid(m_ring.size() - int(n));
        m_flushedTotal = m_totalAppended;
        if (lost > 0) {
            LogRecord note;
            note.type = QtWarningMsg;
            note.category = QStringLiteral("log");
            note.msg = QStringLiteral("%1 records lost: more than %2 in one turn of the event loop")
                           .arg(lost).arg(kRingCapacity);
            note.timestampMs = pending.first().timestampMs;
            pending.prepend(note);
        }
    }

    const QVector<LogBackend*> snap = beginFanOut();
    for (const LogRecord& r : std::as_const(pending)) {
        for (LogBackend* b : snap) {
            if (b->deferred())
                deliver(b, r);
        }
    }
    endFanOut();

    emit logged();
}

void LogCore::finish()
{
    m_finishBy.setRemainingTime(kFinishMs);
    finishBackends();
}

void LogCore::finishBackends()
{
    flushNow();
    const QVector<LogBackend*> snap = beginFanOut();
    for (LogBackend* b : snap)
        b->finish(m_finishBy);
    endFanOut();
    flushNow();      // what they had to say about it
}

// -----------------------------------------------------------------------------
// Categories and rules

QLoggingCategory* LogCore::acquireCategory(const QString& name)
{
    auto it = m_categories.constFind(name);
    if (it != m_categories.constEnd())
        return *it;
    // QLoggingCategory keeps the char* (quirk #36), so own the UTF-8 forever.
    // The QByteArray's buffer stays put when the list reallocates.
    m_ownedCategoryNames.append(name.toUtf8());
    const char* namePtr = m_ownedCategoryNames.last().constData();
    auto* cat = new QLoggingCategory(namePtr);
    m_categories.insert(name, cat);
    return cat;
}

QLoggingCategory& LogCore::category(const QString& name)
{
    QMutexLocker lock(&m_registryMutex);
    return *acquireCategory(name);
}

void LogCore::setRules(const QString& line)
{
    QMutexLocker lock(&m_registryMutex);
    // setFilterRules replaces, so it gets all of them again. For Qt the last one that
    // matches wins, so the order counts.
    for (const QString& part : line.split(u';', Qt::SkipEmptyParts)) {
        const int eq = part.indexOf(u'=');
        if (eq <= 0)
            continue;
        const QString key = part.left(eq).trimmed() + u'=';
        m_rules.removeIf([&key](const QString& rule) { return rule.startsWith(key); });
        m_rules.append(key + part.mid(eq + 1).trimmed());
    }
    QLoggingCategory::setFilterRules(m_rules.join(u'\n'));
}

} // namespace QoreLog
