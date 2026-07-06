#include "log-backend.h"

#include <QReadLocker>
#include <QWriteLocker>

// Map a JS level token to a severity rank (logSeverityRank). Accepts the short
// Logger-method names ("dbg"/"inf"/"wrn"/"err") and the long Qt/`console`
// forms. -1 = unrecognized → caller ignores (no rule installed).
static int parseLevelRank(const QString& s)
{
    const QString l = s.toLower();
    if (l == QLatin1String("dbg") || l == QLatin1String("debug"))        return 0;
    if (l == QLatin1String("inf") || l == QLatin1String("info"))         return 1;
    if (l == QLatin1String("wrn") || l == QLatin1String("warn")
        || l == QLatin1String("warning"))                                return 2;
    if (l == QLatin1String("err") || l == QLatin1String("error")
        || l == QLatin1String("critical") || l == QLatin1String("fatal")) return 3;
    return -1;
}

void LogBackend::setFilter(const QString& category, const QString& minLevel)
{
    const int rank = parseLevelRank(minLevel);
    if (rank < 0)
        return;   // unrecognized level → leave the rule untouched (predictable)
    QWriteLocker l(&m_filterLock);
    m_filters.insert(category, rank);
}

void LogBackend::setDefaultLevel(const QString& minLevel)
{
    const int rank = parseLevelRank(minLevel);
    if (rank < 0)
        return;
    QWriteLocker l(&m_filterLock);
    m_defaultRank = rank;
}

bool LogBackend::accepts(const LogRecord& r) const
{
    const int rank = logSeverityRank(r.type);
    QReadLocker l(&m_filterLock);
    int min = m_defaultRank;
    auto it = m_filters.constFind(r.category);
    if (it != m_filters.constEnd())
        min = *it;
    return rank >= min;
}
