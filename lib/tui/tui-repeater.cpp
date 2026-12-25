#include "tui-repeater.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <yoga/Yoga.h>

// -----------------------------------------------------------------------------

TuiRepeater::TuiRepeater(QObject* parent)
    : TuiItem(parent)
{
    setVisible(false);
}

// -----------------------------------------------------------------------------

int TuiRepeater::count() const
{
    return m_delegates.size();
}

// -----------------------------------------------------------------------------

int TuiRepeater::model() const
{
    return m_model;
}

// -----------------------------------------------------------------------------

QQmlComponent* TuiRepeater::delegate() const
{
    return m_delegate;
}

// -----------------------------------------------------------------------------

void TuiRepeater::setModel(int m)
{
    if (m_model == m)
        return;
    m_model = m;
    emit modelChanged();
    if (m_complete)
        regenerate();
}

// -----------------------------------------------------------------------------

void TuiRepeater::setDelegate(QQmlComponent* d)
{
    if (m_delegate == d)
        return;
    m_delegate = d;
    emit delegateChanged();
    if (m_complete)
        regenerate();
}

// -----------------------------------------------------------------------------

void TuiRepeater::componentComplete()
{
    m_container = qobject_cast<TuiItem*>(parent());
    if (m_container)
        m_ownIndex = m_container->m_children.indexOf(this);

    TuiItem::componentComplete();

    if (m_regenPending)
        regenerate();
    else if (m_model > 0 && m_delegate)
        regenerate();
}

// -----------------------------------------------------------------------------

void TuiRepeater::removeOldDelegatesFromContainer()
{
    if (!m_container)
        return;
    for (auto* obj : m_delegates) {
        if (auto* item = qobject_cast<TuiItem*>(obj)) {
            m_container->m_children.removeOne(item);
            if (item->m_ygNode) {
                YGNodeRef owner = YGNodeGetOwner(item->m_ygNode);
                if (owner)
                    YGNodeRemoveChild(owner, item->m_ygNode);
            }
        }
    }
}

// -----------------------------------------------------------------------------

void TuiRepeater::clearDelegates()
{
    removeOldDelegatesFromContainer();
    for (auto* obj : m_delegates)
        delete obj;
    m_delegates.clear();
}

// -----------------------------------------------------------------------------

void TuiRepeater::regenerate()
{
    if (!m_complete) {
        m_regenPending = true;
        return;
    }
    m_regenPending = false;

    if (!m_container || !m_delegate || m_ownIndex < 0)
        return;

    clearDelegates();

    int n = qMax(0, m_model);
    int base = m_ownIndex + 1;
    for (int i = 0; i < n; ++i) {
        auto* ctx = new QQmlContext(qmlContext(m_delegate), m_delegate);
        TuiItem::setContextName(ctx, QStringLiteral("index"), i);

        QObject* obj = m_delegate->beginCreate(ctx);
        if (!obj) {
            delete ctx;
            continue;
        }

        obj->setParent(m_container);

        if (auto* item = qobject_cast<TuiItem*>(obj))
            m_container->insertChild(base + i, item);

        m_delegate->completeCreate();
        QQmlEngine::setObjectOwnership(obj, QQmlEngine::CppOwnership);
        m_delegates.append(obj);
    }

    m_container->scheduleLayout();
    emit countChanged();
}
