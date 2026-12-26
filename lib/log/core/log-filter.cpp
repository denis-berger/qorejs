#include <qorelog/log-filter.h>

namespace QoreLog {

// `*` stands for any text, dots too. Not a regular expression: the pattern may come from
// the other end of a socket, and one with many `*` would keep that busy for seconds.
static bool globMatches(QStringView pat, QStringView text)
{
    qsizetype p = 0, t = 0, star = -1, from = 0;
    while (t < text.size()) {
        if (p < pat.size() && pat[p] == u'*') {
            star = p++;
            from = t;
        } else if (p < pat.size() && pat[p] == text[t]) {
            ++p;
            ++t;
        } else if (star >= 0) {      // the last star takes one character more
            p = star + 1;
            t = ++from;
        } else {
            return false;
        }
    }
    while (p < pat.size() && pat[p] == u'*')
        ++p;
    return p == pat.size();
}

static int globSpecificity(const QString& pat)
{
    int n = 0;
    for (const QChar c : pat)
        if (c != QLatin1Char('*'))
            ++n;
    return n;
}

// -1 = unrecognized.
static int parseLevelRank(const QString& s)
{
    const QString l = s.toLower();
    if (l == QLatin1String("dbg") || l == QLatin1String("debug"))        return 0;
    if (l == QLatin1String("inf") || l == QLatin1String("info"))         return 1;
    if (l == QLatin1String("wrn") || l == QLatin1String("warn")
        || l == QLatin1String("warning"))                                return 2;
    if (l == QLatin1String("err") || l == QLatin1String("error")
        || l == QLatin1String("critical") || l == QLatin1String("fatal")) return 3;
    // Above any severity: default "off" + per-category rules = a whitelist.
    if (l == QLatin1String("off") || l == QLatin1String("none")
        || l == QLatin1String("quiet"))                                  return 100;
    return -1;
}

bool LogFilter::setFilter(const QString& category, const QString& minLevel)
{
    const int rank = parseLevelRank(minLevel);
    if (rank < 0)
        return false;
    setFilterRank(category, rank);
    return true;
}

void LogFilter::setFilter(const QString& category, QtMsgType minLevel)
{
    setFilterRank(category, logSeverityRank(minLevel));
}

void LogFilter::setFilterRank(const QString& category, int rank)
{
    if (category.contains(QLatin1Char('*'))) {
        GlobFilter g;
        g.pattern = category;
        g.specificity = globSpecificity(category);
        g.rank = rank;
        m_globs.append(g);
    } else {
        m_filters.insert(category, rank);
    }
}

bool LogFilter::setDefaultLevel(const QString& minLevel)
{
    const int rank = parseLevelRank(minLevel);
    if (rank < 0)
        return false;
    m_defaultRank = rank;
    return true;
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
    // Exact beats any glob.
    auto it = m_filters.constFind(r.category);
    if (it != m_filters.constEnd())
        return rank >= *it;
    // Most specific glob; >= makes the later one win a tie.
    int min = m_defaultRank;
    int bestSpec = -1;
    for (const GlobFilter& g : std::as_const(m_globs)) {
        if (g.specificity >= bestSpec && globMatches(g.pattern, r.category)) {
            bestSpec = g.specificity;
            min = g.rank;
        }
    }
    return rank >= min;
}

} // namespace QoreLog
