#pragma once

#include <QHash>
#include <QRegularExpression>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <qorelog/log-core.h>   // LogRecord (accepts() reads r.category / r.type)

namespace QoreLog {

// Severity ranking of QtMsgType. Qt's enum values are NOT in severity order
// (QtInfoMsg = 4 numerically, between Warning and Critical alphabetically but
// above them as an int), so compare via this rank, not the raw QtMsgType.
// Higher rank = more severe. Fatal is unreachable from a log call (err() maps
// to Critical) but ranked highest for correctness.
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

// LogFilter — a reusable category→min-level matcher, extracted from LogBackend
// so more than one owner can carry an independent filter (plan §7.2). It is a
// plain COPYABLE VALUE: no QObject, no internal lock. The OWNER provides any
// locking it needs (LogBackend guards its LogFilter with a QReadWriteLock since
// setFilter runs on the main thread while accepts runs on the emitting thread;
// a NetworkBackend's per-connection filters are main-thread-only and need none).
//
// Filter key semantics (unchanged from the old inline LogBackend filter, plan
// §5.2): a key may be an exact category ("net") OR a glob ("js.*", "*"). `*`
// matches any run of characters including dots (Qt QT_LOGGING_RULES intuition,
// spike §8 #3), so "js.*" matches "js.net" and "js.net.sub". accepts() prefers
// the MOST SPECIFIC matching rule: an exact key always beats a glob; among
// globs the one with the longest literal (most non-`*` chars) wins; equal
// specificity → last set wins. Categories with no matching rule fall back to
// the default level.
class LogFilter {
public:
    // Per-category minimum: records in `category` below `minLevel` are dropped
    // by accepts(). Level tokens: "dbg"/"inf"/"wrn"/"err" (also the long forms),
    // plus "off"/"none" (drop everything — for whitelist-style filters).
    // Unrecognized level → no rule installed (rule left untouched).
    void setFilter(const QString& category, const QString& minLevel);

    // Default minimum for categories without an explicit rule (default "dbg" —
    // accept everything the source gate let through).
    void setDefaultLevel(const QString& minLevel);

    // C++ forms of the two above, taking the minimum as a QtMsgType (no "off" —
    // use the string form for that).
    void setFilter(const QString& category, QtMsgType minLevel);
    void setDefaultLevel(QtMsgType minLevel);

    // True iff `r` meets this filter's per-category/default minimum.
    bool accepts(const LogRecord& r) const;

    // Drop every rule (exact + glob) and restore the accept-all default. The
    // rule set is otherwise additive — there is no "unset one key" — so a filter
    // whose OWNER is transient (a per-connection subscription reused by the next
    // client) resets by clearing rather than trying to undo.
    void clear();

private:
    void setFilterRank(const QString& category, int rank);

    // A compiled glob filter key ("js.*" → anchored regex + specificity = count
    // of non-`*` chars, for most-specific-match precedence in accepts()).
    struct GlobFilter {
        QRegularExpression re;
        int specificity = 0;
        int rank = 0;
    };

    QHash<QString, int> m_filters;   // exact category → severity rank
    QVector<GlobFilter> m_globs;     // glob patterns, insertion-ordered
    int m_defaultRank = 0;           // accept all by default
};

} // namespace QoreLog
