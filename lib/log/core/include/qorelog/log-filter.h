#pragma once

#include <QHash>
#include <QRegularExpression>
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

// Category → minimum-level matcher. A copyable value with no lock; the owner
// synchronizes if needed.
//
// Keys are an exact category ("net") or a glob ("js.*", "*"); `*` also spans
// dots. Most specific rule wins: exact beats glob, then the glob with the most
// literal chars, then the last one set. No match → default level.
class LogFilter {
public:
    // Levels: "dbg"/"inf"/"wrn"/"err" (or long forms), "off"/"none" to drop
    // all. Unknown level → ignored.
    void setFilter(const QString& category, const QString& minLevel);
    void setDefaultLevel(const QString& minLevel);   // default "dbg"

    void setFilter(const QString& category, QtMsgType minLevel);
    void setDefaultLevel(QtMsgType minLevel);

    bool accepts(const LogRecord& r) const;

    // Rules are additive; reset is the only way to undo one.
    void clear();

private:
    void setFilterRank(const QString& category, int rank);

    struct GlobFilter {
        QRegularExpression re;
        int specificity = 0;   // literal (non-`*`) char count
        int rank = 0;
    };

    QHash<QString, int> m_filters;   // exact category → rank
    QVector<GlobFilter> m_globs;     // insertion order
    int m_defaultRank = 0;
};

} // namespace QoreLog
