#include "wui-router.h"
#include "wui-page.h"

#include <QUrl>
#include <QUrlQuery>
#include <QtDebug>

#include <algorithm>

namespace {

QString normalized(QString p)
{
    if (!p.startsWith(u'/'))
        p.prepend(u'/');
    while (p.size() > 1 && p.endsWith(u'/'))
        p.chop(1);
    return p;
}

QStringList segments(const QString& p)
{
    return normalized(p).split(u'/', Qt::SkipEmptyParts);
}

} // namespace

WuiRouter::WuiRouter(QObject* parent) : QObject(parent) {}

WuiRouter::~WuiRouter()
{
    if (m_page && m_page->router() == this)
        m_page->setRouter(nullptr);
}

void WuiRouter::setMode(Mode m)
{
    if (m_mode == m)
        return;
    m_mode = m;
    emit modeChanged();
}

void WuiRouter::setPerViewer(bool p)
{
    if (m_perViewer == p)
        return;
    m_perViewer = p;
    emit perViewerChanged();
}

bool WuiRouter::perViewerEffective() const
{
    return m_perViewer && m_page && m_page->isBroadcast();
}

QStringList WuiRouter::locations() const
{
    QStringList out{m_path};
    for (const QString& p : m_peerLocs)
        if (!out.contains(p))
            out.append(p);
    return out;
}

void WuiRouter::setPeerLocations(const QStringList& paths)
{
    QStringList next;
    for (const QString& p : paths) {
        const QString norm = pathOf(p);
        if (!norm.isEmpty() && !next.contains(norm))
            next.append(norm);
    }
    std::sort(next.begin(), next.end());
    if (next == m_peerLocs)
        return;
    m_peerLocs = next;
    emit locationsChanged();
}

void WuiRouter::componentComplete()
{
    for (QObject* p = parent(); p; p = p->parent()) {
        if (auto* page = qobject_cast<WuiPage*>(p)) {
            m_page = page;
            break;
        }
    }
    if (!m_page) {
        qWarning("Wui: a Router must be inside a Page");
        return;
    }
    if (m_page->router()) {
        qWarning("Wui: a Page has one Router — this one is ignored");
        return;
    }
    m_page->setRouter(this);
}

QString WuiRouter::href() const
{
    const QString pq = m_rawQuery.isEmpty() ? m_path : m_path + u'?' + m_rawQuery;
    return m_mode == Hash ? u'#' + pq : pq;
}

bool WuiRouter::setLocation(const QString& pathAndQuery)
{
    const int q = pathAndQuery.indexOf(u'?');
    const QString rawPath = q < 0 ? pathAndQuery : pathAndQuery.left(q);
    const QString rawQuery = q < 0 ? QString() : pathAndQuery.mid(q + 1);
    const QString path = normalized(QUrl::fromPercentEncoding(rawPath.toUtf8()));
    if (path == m_path && rawQuery == m_rawQuery)
        return false;
    m_path = path;
    m_rawQuery = rawQuery;
    m_query.clear();
    const QUrlQuery uq(rawQuery);
    for (const auto& item : uq.queryItems(QUrl::FullyDecoded))
        m_query.insert(item.first, item.second);
    emit pathChanged();
    return true;
}

void WuiRouter::applyLocation(const QString& loc)
{
    const int h = loc.indexOf(u'#');
    if (m_mode == Hash)
        setLocation(h < 0 ? QString() : loc.mid(h + 1));
    else
        setLocation(h < 0 ? loc : loc.left(h));
}

void WuiRouter::go(const QString& to, bool replace)
{
    if (!setLocation(to) && !replace)
        return;
    if (m_page)
        m_page->navigated(href(), replace);
}

void WuiRouter::navigate(const QString& to) { go(to, false); }
void WuiRouter::replace(const QString& to) { go(to, true); }

void WuiRouter::back()
{
    if (m_page)
        m_page->historyBack();
}

QVariant WuiRouter::match(const QString& pattern) const
{
    QVariantMap params;
    // An invalid QVariant would reach JS as `undefined`; the contract is null.
    return matches(pattern, &params) ? QVariant(params) : QVariant::fromValue(nullptr);
}

bool WuiRouter::matches(const QString& pattern, QVariantMap* params) const
{
    return matchesLoc(pattern, m_path, params);
}

bool WuiRouter::matchesLoc(const QString& pattern, const QString& loc, QVariantMap* params) const
{
    const QStringList pat = segments(pattern);
    const QStringList got = segments(loc);
    params->clear();
    for (int i = 0; i < pat.size(); ++i) {
        const QString& p = pat.at(i);
        if (p == u'*' && i == pat.size() - 1) {
            params->insert(QStringLiteral("*"), QStringList(got.mid(i)).join(u'/'));
            return true;
        }
        if (i >= got.size())
            return false;
        if (p.startsWith(u':'))
            params->insert(p.mid(1), got.at(i));
        else if (p != got.at(i))
            return false;
    }
    return got.size() == pat.size();
}

QString WuiRouter::pathOf(const QString& loc)
{
    // query and fragment off, percent-decoding as the browser would report it
    QString p = loc;
    const int h = p.indexOf(u'#');
    if (h >= 0)
        p.truncate(h);
    const int q = p.indexOf(u'?');
    if (q >= 0)
        p.truncate(q);
    return normalized(QUrl::fromPercentEncoding(p.toUtf8()));
}
