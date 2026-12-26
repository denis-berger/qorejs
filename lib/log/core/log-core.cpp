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

// A plain dynamic property, so the host needn't link this library to set it.
constexpr char kScopeOriginProp[]  = "logOriginScope";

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
    if (!trackingOrigins())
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
    if (auto* app = QCoreApplication::instance())
        QObject::connect(app, &QCoreApplication::aboutToQuit,
                         instance(), &LogCore::flushNow);
}

void LogCore::handler(QtMsgType type, const QMessageLogContext& ctx,
                      const QString& msg)
{
    // Runs on the emitting thread. The chain gets the original ctx, so host
    // output is unchanged by category inference.
    auto* core = instance();
    const QString file = QString::fromLatin1(ctx.file);
    const QString cat  = QString::fromLatin1(ctx.category);
    LogRecord rec{ type, core->inferCategory(cat, file), file, ctx.line, msg,
                   QDateTime::currentMSecsSinceEpoch(), currentOrigin() };
    core->append(rec);

    if (s_prev && s_prev != &LogCore::handler && !core->m_muteChain.loadRelaxed())
        s_prev(type, ctx, msg);

    core->fanOut(rec);

    // One queued flush per burst, however many records or threads.
    if (!QCoreApplication::closingDown() && core->m_flushScheduled.testAndSetOrdered(0, 1))
        QMetaObject::invokeMethod(core, &LogCore::flushDeferred,
                                  Qt::QueuedConnection);
}

void LogCore::append(const LogRecord& r)
{
    QMutexLocker lock(&m_ringMutex);
    if (m_ring.size() == kRingCapacity)
        m_ring.removeFirst();      // O(n); fine while cold
    m_ring.append(r);
    ++m_totalAppended;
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

    // QMessageLogContext keeps the raw pointers: the buffers must outlive s_prev.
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
// Backends

void LogCore::addBackend(LogBackend* b)
{
    if (!b)
        return;
    // Ownership moves here, not at the factory: an unregistered backend stays
    // JS-owned and collectable.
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
            return;                      // not ours to delete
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
        if (b->deferred())
            continue;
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
        if (n > m_ring.size())
            n = m_ring.size();   // a flood outran the drain past a full ring
        pending = m_ring.mid(m_ring.size() - int(n));
        m_flushedTotal = m_totalAppended;
    }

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
    // setFilterRules replaces, so re-apply the merged set; a repeated key wins.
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

} // namespace QoreLog
