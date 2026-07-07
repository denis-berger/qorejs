#include "log-core.h"
#include "log-backend.h"
#include "log-file-backend.h"
#include "log-logger.h"

#include <QDateTime>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMessageLogger>
#include <QMessageLogContext>
#include <QMutexLocker>
#include <QUrl>
#include <QVariantMap>

LogCore::LogCore() = default;

LogCore* LogCore::instance()
{
    // Function-local static: one LogCore per process, living in this plugin .so.
    // Its members (registry, ring) are the single shared copies — not duplicated
    // into every static lib that touches logging (§2.1).
    static LogCore core;
    return &core;
}

QtMessageHandler LogCore::s_prev = nullptr;
bool LogCore::s_installed = false;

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
                   QDateTime::currentMSecsSinceEpoch() };
    core->append(rec);

    // Synchronous chain → the previous handler does the real stdout/stderr
    // write (qorejs: scriptMessageHandler; qoreml: its own). This is what keeps
    // existing scripts byte-identical and removes any exit-drain dependency.
    if (s_prev && s_prev != &LogCore::handler)
        s_prev(type, ctx, msg);

    // Fan out to additional backends (file, future LogView/network) AFTER the
    // implicit stderr chain. Each backend applies its own filter. Synchronous
    // (see log-backend.h) — FileBackend serializes its writes; the deferred
    // main-thread flush returns when a frame-sensitive backend needs it.
    core->fanOut(rec);
}

void LogCore::append(const LogRecord& r)
{
    QMutexLocker lock(&m_ringMutex);
    if (m_ring.size() == kRingCapacity)
        m_ring.removeFirst();      // O(n) but cold path; revisit as a ring index if hot
    m_ring.append(r);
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
static QString levelLabel(QtMsgType t)
{
    switch (t) {
    case QtDebugMsg:    return QStringLiteral("dbg");
    case QtInfoMsg:     return QStringLiteral("inf");
    case QtWarningMsg:  return QStringLiteral("wrn");
    case QtCriticalMsg: return QStringLiteral("err");
    default:            return QStringLiteral("err");  // QtFatalMsg clamped (a log call never routes fatal)
    }
}

QVariantList LogCore::history()
{
    QVariantList out;
    QMutexLocker lock(&m_ringMutex);
    out.reserve(m_ring.size());
    for (const LogRecord& r : std::as_const(m_ring)) {
        QVariantMap m;
        m.insert(QStringLiteral("level"),    levelLabel(r.type));
        m.insert(QStringLiteral("category"), r.category);
        m.insert(QStringLiteral("file"),     r.file);
        m.insert(QStringLiteral("line"),     r.line);
        m.insert(QStringLiteral("time"),     r.timestampMs);
        m.insert(QStringLiteral("msg"),      r.msg);
        out.append(m);
    }
    return out;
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

LogBackend* LogCore::fileBackend(const QString& path)
{
    // NOT parented — the JS caller owns the returned object until addBackend()
    // promotes it to process lifetime. An unregistered FileBackend is thus
    // collectable (its QFile closes on destruction) rather than leaking an open
    // fd for the process lifetime.
    return new FileBackend(path);
}

void LogCore::fanOut(const LogRecord& r)
{
    // Snapshot under the lock so an addBackend() during iteration (another
    // thread registering a backend) is safe; emitRecord runs unlocked (a
    // backend that logs would otherwise recurse on m_backendMutex).
    QVector<LogBackend*> snap;
    {
        QMutexLocker lock(&m_backendMutex);
        snap = m_backends;
    }
    if (snap.isEmpty())
        return;
    for (LogBackend* b : std::as_const(snap)) {
        if (b->accepts(r))
            b->emitRecord(r);
    }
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
