#include <qorelog/log-backend.h>

#include <QReadLocker>
#include <QWriteLocker>

namespace QoreLog {

// The category→min-level matching logic lives in LogFilter (log-filter.cpp);
// LogBackend only wraps it with the read/write lock that guards concurrent
// setFilter (main thread) vs accepts (emitting thread) access.

void LogBackend::setFilter(const QString& category, const QString& minLevel)
{
    QWriteLocker l(&m_filterLock);
    m_filter.setFilter(category, minLevel);
}

void LogBackend::setDefaultLevel(const QString& minLevel)
{
    QWriteLocker l(&m_filterLock);
    m_filter.setDefaultLevel(minLevel);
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
