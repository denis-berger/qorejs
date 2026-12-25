#include "wui-page.h"
#include "wui-router.h"
#include "wui-sync.h"
#include "wui-viewport.h"

#include <QSet>
#include <QTimer>

#include <functional>

WuiPage::WuiPage(QObject* parent) : WuiElement(parent)
{
    setProperty("tag", QStringLiteral("page"));
    // The sync core exists from the start (peers may attach before the tree is
    // complete; it queues them) and lives as long as the document.
    m_sync = new WuiSync(this);
    connect(m_sync, &WuiSync::peerClosed, this, &WuiPage::closed);
    connect(m_sync, &WuiSync::peerRefused, this, &WuiPage::refused);
    connect(m_sync, &WuiSync::viewersChanged, this, &WuiPage::viewersChanged);
}

WuiPage::~WuiPage()
{
    delete m_sync;    // before the tree it watches goes
    m_sync = nullptr;
}

int WuiPage::viewers() const
{
    return m_sync ? m_sync->viewers() : 0;
}

int WuiPage::actingViewer() const
{
    return m_sync ? m_sync->actingViewer() : 0;
}

bool WuiPage::hasViewer(int viewer, QObject* element) const
{
    return m_sync && m_sync->hasViewer(viewer, element);
}

int WuiPage::viewersOf(QObject* element) const
{
    return m_sync ? m_sync->viewersOf(element) : 0;
}

void WuiPage::setChannel(QObject* ch)
{
    if (m_channel == ch)
        return;
    m_channel = ch;
    emit channelChanged();
    attach(ch);
}

void WuiPage::attach(QObject* ch)
{
    if (ch && m_sync)
        m_sync->attach(ch);
}

QVariantMap WuiPage::render(const QString& href, int breakpoint, const QString& loc)
{
    if (!m_sync)
        return {};
    // A hash-mode location never reaches the server (the fragment is not sent):
    // it renders from the last location the browser reported (the wui_loc
    // cookie), and the env handshake corrects a stale one.
    const bool hash = m_router && m_router->mode() == WuiRouter::Hash;
    const QString& known = hash ? loc : href;
    WuiRouter::Location at;         // §9.18a: this tab's own view, not the document's
    if (!m_broadcast) {
        if (m_router && !known.isEmpty())
            m_router->applyLocation(m_router->locate(known));
        if (m_viewport && breakpoint >= -1 && breakpoint < m_viewport->count())
            m_viewport->applyIndex(breakpoint);
    } else if (m_router && m_router->perViewerEffective()) {
        // A per-viewer broadcast page: the request's path renders its own
        // projection. The document's path (and every other viewer) is left
        // exactly as it was.
        at = m_router->locate(known);
    }
    QVariantMap r = m_sync->render(at.path);
    if (hash && (!m_broadcast || !at.path.isEmpty()))
        r.insert(QStringLiteral("loc"), at.path.isEmpty() ? m_router->href() : m_router->hrefOf(at));
    return r;
}

void WuiPage::componentComplete()
{
    WuiElement::componentComplete();
    // The first dump waits one loop turn: componentComplete runs while the
    // creator is still finishing the tree (children complete in their own
    // order, bindings are still settling), and the host's load() has not
    // returned yet.
    QPointer<WuiSync> sync = m_sync;
    QTimer::singleShot(0, this, [sync] { if (sync) sync->start(); });
}

void WuiPage::setRouter(WuiRouter* r)
{
    if (m_router == r)
        return;
    m_router = r;
    emit routerChanged();
}

void WuiPage::setViewport(WuiViewport* v)
{
    m_viewport = v;
    mediaChanged();
}

void WuiPage::deliverFocus(WuiElement* el)
{
    if (m_sync)
        m_sync->deliverFocus(el);
}

QStringList WuiPage::clientScripts() const
{
    QStringList out;
    QSet<QString> seen;
    const auto add = [&out, &seen](const QStringList& urls) {
        for (const QString& u : urls) {
            if (!seen.contains(u)) {
                seen.insert(u);
                out.append(u);
            }
        }
    };
    add(m_scripts);
    std::function<void(const WuiElement*)> walk = [&](const WuiElement* e) {
        add(e->scripts());
        for (const WuiElement* c : e->childElements())
            walk(c);
    };
    for (const WuiElement* c : childElements())
        walk(c);
    return out;
}

void WuiPage::deliverPushes(WuiElement* el)
{
    if (m_sync)
        m_sync->deliverPushes(el);
}

void WuiPage::deliverModal(WuiElement* el, bool show)
{
    if (m_sync)
        m_sync->deliverModal(el, show);
}

void WuiPage::navigated(const WuiRouter::Location& to, bool replace)
{
    if (m_sync)
        m_sync->navigated(to, replace);
}

void WuiPage::historyBack()
{
    if (m_sync)
        m_sync->back();
}

void WuiPage::mediaChanged()
{
    if (m_sync)
        m_sync->mediaChanged();
}
