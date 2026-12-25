#include "wui-route.h"
#include "wui-element.h"
#include "wui-page.h"
#include "wui-router.h"

#include <QQmlContext>
#include <QtDebug>

#include <utility>

WuiRoute::WuiRoute(QObject* parent) : WuiSlot(parent) {}

WuiRoute::~WuiRoute()
{
    if (m_host)
        m_host->dropSlot(this);
    setHost(nullptr);
    if (m_item) {
        disconnect(m_item, nullptr, this, nullptr);
        delete m_item;
        delete m_ctx;
    }
}

void WuiRoute::setPath(const QString& p)
{
    if (m_path == p)
        return;
    m_path = p;
    emit pathChanged();
    evaluate();
}

void WuiRoute::setDelegate(QQmlComponent* d)
{
    if (m_delegate == d)
        return;
    m_delegate = d;
    emit delegateChanged();
    m_reset = true;
    evaluate();
}

void WuiRoute::componentComplete()
{
    m_complete = true;
    for (QObject* p = parent(); p; p = p->parent()) {
        if (auto* page = qobject_cast<WuiPage*>(p)) {
            m_page = page;
            break;
        }
        m_nested = m_nested || qobject_cast<WuiRoute*>(p);
    }
    if (!m_page) {
        qWarning("Wui: a Route must be inside a Page");
        return;
    }
    // The Router may complete after this Route; the page says when it arrives.
    connect(m_page, &WuiPage::routerChanged, this, &WuiRoute::bindRouter);
    bindRouter();
}

void WuiRoute::bindRouter()
{
    if (m_router)
        disconnect(m_router, nullptr, this, nullptr);
    m_router = m_page ? m_page->router() : nullptr;
    if (m_router) {
        connect(m_router, &WuiRouter::pathChanged, this, &WuiRoute::evaluate);
        // §9.18a: a route also lives while any viewer of a per-viewer router
        // is on it — the union moved.
        connect(m_router, &WuiRouter::locationsChanged, this, &WuiRoute::evaluate);
    }
    evaluate();
}

bool WuiRoute::matches(QVariantMap* params) const
{
    if (!m_router || !m_delegate)
        return false;
    // Nested in another route's page, it follows the document's path (§9.18a):
    // its nodes go to every viewer of the outer route.
    if (m_nested || !m_router->perViewerEffective())
        return m_router->matches(m_path, params);
    // The document's path decides the params (the last navigation); any viewer's
    // location keeps the route alive.
    for (const QString& path : m_router->locations())
        if (WuiRouter::matchesPath(m_path, path, params))
            return true;
    return false;
}

void WuiRoute::evaluate()
{
    if (!m_complete)
        return;
    // Creating the delegate or changing its params can navigate again.
    if (m_evaluating) {
        m_again = true;
        return;
    }
    m_evaluating = true;
    do {
        m_again = false;
        evaluateOnce();
    } while (m_again);
    m_evaluating = false;
}

void WuiRoute::evaluateOnce()
{
    QVariantMap params;
    const bool matched = matches(&params);
    if (std::exchange(m_reset, false) || !matched)
        drop();
    if (!matched)
        return;
    if (m_item) {
        if (params == m_params)
            return;
        m_params = params;
        if (m_declared.contains(QStringLiteral("params")))
            m_item->setProperty("params", params);
        else
            setName(m_ctx, QStringLiteral("params"), params);
        emit paramsChanged();
        return;
    }
    m_params = params;
    QQmlContext* ctx = nullptr;
    QSet<QString> declared;
    WuiElement* item = instantiate(m_delegate, {{QStringLiteral("params"), params}}, &ctx, &declared);
    if (!item)
        return;
    if (QVariantMap now; m_reset || !matches(&now)) {
        retire(item, ctx);       // it left while it was created: never shown
        return;
    }
    m_item = item;
    m_ctx = ctx;
    m_declared = declared;
    m_items = {m_item};
    itemsChanged();
    emit paramsChanged();
    emit activeChanged();
}

void WuiRoute::drop()
{
    if (!m_item)
        return;
    WuiElement* item = m_item;
    QQmlContext* ctx = m_ctx;
    m_item = nullptr;
    m_ctx = nullptr;
    m_items.clear();
    itemsChanged();
    retire(item, ctx);
    emit activeChanged();
}

void WuiRoute::itemDestroyed(QObject* obj)
{
    if (static_cast<QObject*>(m_item) != obj)
        return;
    m_item = nullptr;
    m_items.clear();
    if (m_ctx)
        m_ctx->deleteLater();
    m_ctx = nullptr;
    itemsChanged();
    emit activeChanged();
}
