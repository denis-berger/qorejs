#include "log-core.h"
#include "log-logger.h"

#include <QLoggingCategory>
#include <QMessageLogger>
#include <QMessageLogContext>
#include <QMutexLocker>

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
    // global.
    instance()->append({ type, QString::fromLatin1(ctx.category),
                         QString::fromLatin1(ctx.file), ctx.line, msg });

    // Synchronous chain → the previous handler does the real stdout/stderr
    // write (qorejs: scriptMessageHandler; qoreml: its own). This is what keeps
    // existing scripts byte-identical and removes any exit-drain dependency.
    if (s_prev && s_prev != &LogCore::handler)
        s_prev(type, ctx, msg);
}

void LogCore::append(const LogRecord& r)
{
    QMutexLocker lock(&m_ringMutex);
    if (m_ring.size() == kRingCapacity)
        m_ring.removeFirst();      // O(n) but cold path; revisit as a ring index if hot
    m_ring.append(r);
}

// -----------------------------------------------------------------------------
// Category registry + logger cache

QLoggingCategory* LogCore::acquireCategory(const QString& name)
{
    auto it = m_categories.constFind(name);
    if (it != m_categories.constEnd())
        return *it;
    // QLoggingCategory("name") registers in Qt's global category list at
    // runtime; the registry owns it for process lifetime (spike #3 #1).
    auto* cat = new QLoggingCategory(name.toUtf8().constData());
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
