#include "wui-router.h"
#include "wui-page.h"

#include <QUrl>
#include <QUrlQuery>
#include <QtDebug>

namespace {

QStringList decodedSegments(const QString& path)
{
    QStringList out;
    for (const QString& s : path.split(u'/', Qt::SkipEmptyParts))
        out << QUrl::fromPercentEncoding(s.toUtf8());
    return out;
}

// One spelling per path, whoever wrote it (`/a b/`, `/a%20b`): split BEFORE
// decoding, so an encoded `/` stays inside its segment.
QString canonical(const QString& path)
{
    QString out;
    for (const QString& s : decodedSegments(path))
        out += u'/' + QString::fromLatin1(QUrl::toPercentEncoding(s, "!$&'()*+,;=:@"));
    return out.isEmpty() ? QStringLiteral("/") : out;
}

WuiRouter::Location split(const QString& pathAndQuery)
{
    const qsizetype q = pathAndQuery.indexOf(u'?');
    return {canonical(q < 0 ? pathAndQuery : pathAndQuery.left(q)),
            q < 0 ? QString() : pathAndQuery.mid(q + 1)};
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
    QStringList out{m_loc.path};
    for (const QString& p : m_peerLocs)
        if (p != m_loc.path)
            out.append(p);
    return out;
}

void WuiRouter::setPeerLocations(QStringList paths)
{
    paths.removeDuplicates();
    paths.sort();
    if (paths == m_peerLocs)
        return;
    m_peerLocs = paths;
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

WuiRouter::Location WuiRouter::locate(const QString& loc) const
{
    const qsizetype h = loc.indexOf(u'#');
    if (m_mode == Hash)
        return split(h < 0 ? QString() : loc.mid(h + 1));
    return split(h < 0 ? loc : loc.left(h));
}

QString WuiRouter::hrefOf(const Location& l) const
{
    const QString pq = l.query.isEmpty() ? l.path : l.path + u'?' + l.query;
    return m_mode == Hash ? u'#' + pq : pq;
}

QString WuiRouter::href() const { return hrefOf(m_loc); }

void WuiRouter::applyLocation(const Location& l, const std::function<void()>& moved)
{
    if (l == m_loc)
        return;
    m_loc = l;
    m_path = u'/' + decodedSegments(l.path).join(u'/');
    m_query.clear();
    const QUrlQuery uq(l.query);
    for (const auto& item : uq.queryItems(QUrl::FullyDecoded))
        m_query.insert(item.first, item.second);
    if (moved)
        moved();
    emit pathChanged();
}

void WuiRouter::go(const QString& to, bool replace)
{
    // In path mode a fragment is the browser's, not part of the path.
    const Location l = m_mode == Hash ? split(to) : locate(to);
    const auto announce = [this, l, replace] {
        if (m_page)
            m_page->navigated(l, replace);
    };
    // Already there: only `replace` has something to say — or, when each viewer
    // has its own location, the viewers who are elsewhere (§9.18a).
    if (l == m_loc && (replace || perViewerEffective()))
        announce();
    else
        applyLocation(l, announce);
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
    return matchesPath(pattern, m_loc.path, params);
}

bool WuiRouter::matchesPath(const QString& pattern, const QString& path, QVariantMap* params)
{
    const QStringList pat = pattern.split(u'/', Qt::SkipEmptyParts);
    const QStringList got = decodedSegments(path);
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
