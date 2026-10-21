#include <qorelog/log-filter.h>

namespace QoreLog {

// Compile a category glob ("js.*") into an anchored regex: `*` → `.*` (matches
// any run incl. dots, per Qt's QT_LOGGING_RULES intuition — spike §8 #3), every
// other char regex-escaped. Qt's own QLoggingCategory rules do the same shape.
static QRegularExpression compileCategoryGlob(const QString& pat)
{
    QString rx;
    rx.reserve(pat.size() * 2);
    for (const QChar c : pat) {
        if (c == QLatin1Char('*'))
            rx += QStringLiteral(".*");
        else
            rx += QRegularExpression::escape(c);
    }
    QRegularExpression re(u'^' + rx + u'$');
    re.optimize();
    return re;
}

// Specificity = count of non-`*` chars. Used by accepts() to pick the
// most-specific matching rule (exact key = full length; "js.*" beats "*").
static int globSpecificity(const QString& pat)
{
    int n = 0;
    for (const QChar c : pat)
        if (c != QLatin1Char('*'))
            ++n;
    return n;
}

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
    // "off"/"none" — a rank above any record's severity, so accepts() rejects
    // everything. Lets a default level of "off" + explicit per-category rules
    // express a whitelist ("only these categories"). logSeverityRank tops out
    // at Fatal=4; use 100 for headroom.
    if (l == QLatin1String("off") || l == QLatin1String("none")
        || l == QLatin1String("quiet"))                                  return 100;
    return -1;
}

void LogFilter::setFilter(const QString& category, const QString& minLevel)
{
    const int rank = parseLevelRank(minLevel);
    if (rank < 0)
        return;   // unrecognized level → leave the rule untouched (predictable)
    setFilterRank(category, rank);
}

void LogFilter::setFilter(const QString& category, QtMsgType minLevel)
{
    setFilterRank(category, logSeverityRank(minLevel));
}

void LogFilter::setFilterRank(const QString& category, int rank)
{
    if (category.contains(QLatin1Char('*'))) {
        // Glob key (e.g. "js.*", "*"): compile + append. Exact keys live in the
        // hash for the fast path; globs are scanned in accepts() only on a miss.
        GlobFilter g;
        g.re = compileCategoryGlob(category);
        g.specificity = globSpecificity(category);
        g.rank = rank;
        m_globs.append(g);
    } else {
        m_filters.insert(category, rank);
    }
}

void LogFilter::setDefaultLevel(const QString& minLevel)
{
    const int rank = parseLevelRank(minLevel);
    if (rank < 0)
        return;
    m_defaultRank = rank;
}

void LogFilter::setDefaultLevel(QtMsgType minLevel)
{
    m_defaultRank = logSeverityRank(minLevel);
}

void LogFilter::clear()
{
    m_filters.clear();
    m_globs.clear();
    m_defaultRank = 0;
}

bool LogFilter::accepts(const LogRecord& r) const
{
    const int rank = logSeverityRank(r.type);
    // 1. Exact key (fast path). An exact rule always wins — it is maximally
    //    specific, so a glob that also matches is never consulted for it.
    auto it = m_filters.constFind(r.category);
    if (it != m_filters.constEnd())
        return rank >= *it;
    // 2. Globs: among those matching the category, pick the MOST SPECIFIC
    //    (longest literal); equal specificity → last-set wins (>= overwrites in
    //    insertion order). Falls through to the default if none match.
    int min = m_defaultRank;
    int bestSpec = -1;
    for (const GlobFilter& g : std::as_const(m_globs)) {
        if (g.specificity >= bestSpec && g.re.match(r.category).hasMatch()) {
            bestSpec = g.specificity;
            min = g.rank;
        }
    }
    return rank >= min;
}

} // namespace QoreLog
