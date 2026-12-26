#include "tui-repeater.h"

#include "js-hold.h"
#include "tui-screen-base.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlProperty>
#include <yoga/Yoga.h>

// -----------------------------------------------------------------------------

TuiRepeater::TuiRepeater(QObject* parent)
    : TuiItem(parent)
{
    setVisible(false);
}

// -----------------------------------------------------------------------------

TuiRepeater::~TuiRepeater()
{
    clearDelegates();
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
    m_delegateHold = tui::holdForScript(this, d);
    emit delegateChanged();
    if (m_complete)
        regenerate();
}

// -----------------------------------------------------------------------------

void TuiRepeater::componentComplete()
{
    TuiItem::componentComplete();
    if (m_model > 0 && m_delegate)
        regenerate();
}

// -----------------------------------------------------------------------------

// Take the bindings off `object` and off what is in it: writing a property
// through QQmlProperty does that, also with the value it has.
static void dropBindings(QObject* object)
{
    const QMetaObject* mo = object->metaObject();
    for (int i = 0; i < mo->propertyCount(); ++i) {
        const QMetaProperty property = mo->property(i);
        if (property.isWritable())
            QQmlProperty(object, QString::fromLatin1(property.name()))
                .write(property.read(object));
    }
    for (QObject* child : object->children())
        dropBindings(child);
}

// -----------------------------------------------------------------------------

void TuiRepeater::clearDelegates()
{
    // Out of the tree now, but deleted later: it is often a handler of a delegate
    // that changes the model, and Qt aborts the process over an object deleted in
    // its own handler. The bindings of a delegate must not run any more, though:
    // the data they read is often gone already. They go with the context. The one
    // delegate whose handler runs keeps it, for the rest of that handler.
    TuiScreenBase* screen = findScreen();
    const QVector<Instance> old = std::exchange(m_delegates, {});
    for (const Instance& it : old) {
        if (!it.object)
            continue;
        auto* item = qobject_cast<TuiItem*>(it.object.data());
        const bool inHandler = item && screen && screen->isDispatchingTo(item);
        if (item) {
            if (TuiItem* container = item->m_parentItem)
                container->unlinkChild(item);
            item->setVisible(false);
        }
        if (inHandler)
            dropBindings(it.object);
        else
            delete it.context;
        if (it.object)
            it.object->deleteLater();
    }
}

// -----------------------------------------------------------------------------

void TuiRepeater::regenerate()
{
    // A delegate may change the model while it is created. A component makes one
    // object at a time, so this waits.
    if (m_regenerating) {
        m_regenAgain = true;
        return;
    }
    TuiItem* container = m_parentItem;
    if (!container || !m_delegate)
        return;

    m_regenerating = true;
    TuiScreenBase* screen = findScreen();
    for (int i = 0; screen && i < m_delegates.size(); ++i) {
        auto* item = qobject_cast<TuiItem*>(m_delegates.at(i).object.data());
        const int position = item ? screen->focusPositionIn(item) : -1;
        if (position >= 0) {
            m_focusDelegate = i;
            m_focusPosition = position;
        }
    }
    clearDelegates();

    const int n = qMax(0, m_model);
    for (int i = 0; i < n && !m_regenAgain; ++i) {
        auto* ctx = new QQmlContext(tui::contextFor(m_delegate, this));
        auto* index = new TuiRepeaterIndex(i);
        ctx->setContextObject(index);

        QObject* obj = m_delegate->beginCreate(ctx);
        if (!obj) {
            delete ctx;
            delete index;
            continue;
        }
        ctx->setParent(obj);
        index->setParent(obj);

        obj->setParent(container);
        QQmlEngine::setObjectOwnership(obj, QQmlEngine::CppOwnership);
        m_delegates.append({obj, ctx});
        if (auto* item = qobject_cast<TuiItem*>(obj))
            container->insertChild(container->m_children.indexOf(this) + 1 + i, item);

        m_delegate->completeCreate();
    }
    m_regenerating = false;
    if (screen && !m_regenAgain && m_focusDelegate >= 0) {
        const int i = qMin(std::exchange(m_focusDelegate, -1), int(m_delegates.size()) - 1);
        if (auto* item = i < 0 ? nullptr : qobject_cast<TuiItem*>(m_delegates.at(i).object.data()))
            screen->focusPosition(item, m_focusPosition);
    }

    container->scheduleLayout();
    emit countChanged();
    if (std::exchange(m_regenAgain, false))
        QMetaObject::invokeMethod(this, &TuiRepeater::regenerate, Qt::QueuedConnection);
}
