#include "wui-slot.h"
#include "keyed-list.h"
#include "wui-element.h"

#include <QJSValue>
#include <QQmlContext>
#include <QQmlEngine>
#include <QtDebug>

WuiSlot::WuiSlot(QObject* parent) : QObject(parent) {}

WuiSlot::~WuiSlot() { leaveHost(); }

void WuiSlot::leaveHost()
{
    if (m_host)
        m_host->dropSlot(this);
    m_host = nullptr;
}

void WuiSlot::setDelegate(QQmlComponent* d)
{
    if (m_delegate == d)
        return;
    m_delegate = d;
    emit delegateChanged();
    m_reset = true;
    update();
}

void WuiSlot::update()
{
    if (!m_complete)
        return;
    if (m_updating) {
        m_again = true;
        return;
    }
    m_updating = true;
    do {
        m_again = false;
        updateOnce();
    } while (m_again);
    m_updating = false;
}

void WuiSlot::setHost(WuiElement* host)
{
    m_host = host;
}

void WuiSlot::itemsChanged()
{
    if (m_host)
        m_host->rebuildChildren();
}

void WuiSlot::setName(QQmlContext* ctx, const QString& name, const QVariant& value)
{
    static const char kept[] = "_qore_contextNames";
    QQmlEngine* engine = ctx->engine();
    QJSValue names = engine->property(kept).value<QJSValue>();
    if (!names.isObject()) {
        names = engine->newObject();
        engine->setProperty(kept, QVariant::fromValue(names));
    }
    if (!names.hasProperty(name))
        names.setProperty(name, true);
    ctx->setContextProperty(name, value);
}

WuiElement* WuiSlot::instantiate(QQmlComponent* c, const QVariantMap& names,
                                 QQmlContext** ctxOut, QSet<QString>* declared)
{
    QQmlContext* parentCtx = c->creationContext();
    if (!parentCtx)
        parentCtx = qmlContext(this);
    if (!parentCtx)
        return nullptr;
    auto* ctx = new QQmlContext(parentCtx, this);
    for (auto it = names.begin(); it != names.end(); ++it)
        setName(ctx, it.key(), it.value());

    QObject* obj = c->beginCreate(ctx);
    if (!obj) {
        qWarning().noquote() << "Wui: delegate failed:" << c->errorString();
        delete ctx;
        return nullptr;
    }
    // Before the delegate completes: a Route or Router in it looks for its Page through its parents
    // then.
    obj->setParent(this);
    QVariantMap init;
    for (auto it = names.begin(); it != names.end(); ++it) {
        const QByteArray name = it.key().toUtf8();
        if (obj->metaObject()->indexOfProperty(name.constData()) >= 0) {
            init.insert(it.key(), it.value().metaType() == QMetaType::fromType<QJSValue>()
                ? keyed::valueFor(obj, name.constData(), it.value().value<QJSValue>())
                : it.value());
            declared->insert(it.key());
        }
    }
    if (!init.isEmpty())
        c->setInitialProperties(obj, init);
    c->completeCreate();

    auto* el = qobject_cast<WuiElement*>(obj);
    if (!el) {
        qWarning("Wui: a delegate must be a Wui element (Li, Div, …), not %s",
                 obj->metaObject()->className());
        delete obj;
        delete ctx;
        return nullptr;
    }
    // CppOwnership: a delegate's `destroy()` is refused, as with QtQuick's Repeater; the model
    // decides. A C++ delete still takes the item with it.
    QQmlEngine::setObjectOwnership(el, QQmlEngine::CppOwnership);
    connect(el, &QObject::destroyed, this, &WuiSlot::itemDestroyed);
    *ctxOut = ctx;
    return el;
}

void WuiSlot::retire(WuiElement* item, QQmlContext* ctx)
{
    if (item) {
        disconnect(item, &QObject::destroyed, this, &WuiSlot::itemDestroyed);
        item->m_parentElement = nullptr;
        item->deleteLater();
    }
    if (ctx)
        ctx->deleteLater();    // posted after the item, so deleted after it
}
