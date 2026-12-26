#include <qorelog/log-backend.h>

#include <QReadLocker>
#include <QWriteLocker>

namespace QoreLog {

void LogBackend::setFilter(const QString& category, const QString& minLevel)
{
    QWriteLocker l(&m_filterLock);
    const bool known = m_filter.setFilter(category, minLevel);
    l.unlock();
    if (!known)
        misusedLevel(minLevel);
}

void LogBackend::setDefaultLevel(const QString& minLevel)
{
    QWriteLocker l(&m_filterLock);
    const bool known = m_filter.setDefaultLevel(minLevel);
    l.unlock();
    if (!known)
        misusedLevel(minLevel);
}

void LogBackend::misusedLevel(const QString& level) const
{
    LogCore::misuse(this, QStringLiteral("unknown level '%1' (dbg, inf, wrn, err or off)")
                              .arg(level));
}

void LogBackend::report(const QString& what) const
{
    LogCore::warnFrom(this, what);
}

void LogBackend::setFilter(const QString& category, QtMsgType minLevel)
{
    QWriteLocker l(&m_filterLock);
    m_filter.setFilter(category, minLevel);
}

void LogBackend::setDefaultLevel(QtMsgType minLevel)
{
    QWriteLocker l(&m_filterLock);
    m_filter.setDefaultLevel(minLevel);
}

void LogBackend::clearFilters()
{
    QWriteLocker l(&m_filterLock);
    m_filter.clear();
}

void LogBackend::setOriginFilter(const QString& origin)
{
    QWriteLocker l(&m_filterLock);
    m_origin = origin;
}

bool LogBackend::accepts(const LogRecord& r) const
{
    QReadLocker l(&m_filterLock);
    if (!m_origin.isEmpty() && r.origin != m_origin)
        return false;
    return m_filter.accepts(r);
}

} // namespace QoreLog
