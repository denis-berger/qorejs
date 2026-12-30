#pragma once

#include <QHash>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <qorelog/log-core.h>

namespace QoreLog {

// QtMsgType's numeric order is not severity order (QtInfoMsg == 4): compare ranks.
inline int logSeverityRank(QtMsgType t)
{
    switch (t) {
    case QtDebugMsg:    return 0;
    case QtInfoMsg:     return 1;
    case QtWarningMsg:  return 2;
    case QtCriticalMsg: return 3;
    case QtFatalMsg:    return 4;
    default:            return 3;
    }
}

// The minimum level per category. A plain value, without a lock.
//
// A key is a category ("net") or a pattern ("js.*", "*") whose `*` spans dots too. The exact one wins,
// then the pattern with the most literal characters, then the last one set, then the default level.
class LogFilter {
public:
    // Levels: "dbg", "inf", "wrn", "err" or their long forms, "off" or "none" for nothing at all. False
    // for an unknown one, which changes nothing.
    bool setFilter(const QString& category, const QString& minLevel);
    bool setDefaultLevel(const QString& minLevel);   // default "dbg"

    void setFilter(const QString& category, QtMsgType minLevel);
    void setDefaultLevel(QtMsgType minLevel);

    bool accepts(const LogRecord& r) const;

    // The only way to undo a rule.
    void clear();

private:
    void setFilterRank(const QString& category, int rank);

    struct GlobFilter {
        QString pattern;
        int specificity = 0;   // literal (non-`*`) char count
        int rank = 0;
    };

    QHash<QString, int> m_filters;   // exact category → rank
    QVector<GlobFilter> m_globs;     // insertion order
    int m_defaultRank = 0;
};

} // namespace QoreLog
