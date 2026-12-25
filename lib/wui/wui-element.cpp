#include "wui-element.h"
#include "wui-page.h"
#include "wui-slot.h"

#include <QCoreApplication>
#include <QEvent>
#include <QtDebug>

#include <utility>

static constexpr int kMaxWaitingPushes = 100;      // MAX_QUEUED_PUSHES in lib/web/wui.js

static const auto kHandlersEvent = QEvent::Type(QEvent::registerEventType());

WuiElement::WuiElement(QObject* parent) : QObject(parent) {}

WuiElement::~WuiElement()
{
    // A child outliving this element (reparented elsewhere) must not keep a
    // dangling parent pointer; nor may a Repeater slot.
    for (WuiElement* c : std::as_const(m_children))
        if (c->m_parentElement == this)
            c->m_parentElement = nullptr;
    for (QObject* s : std::as_const(m_slots))
        if (auto* r = qobject_cast<WuiSlot*>(s))
            r->setHost(nullptr);
}

QQmlListProperty<QObject> WuiElement::data()
{
    return {this, this, &appendData, &dataCount, &dataAt, nullptr};
}

void WuiElement::appendData(QQmlListProperty<QObject>* list, QObject* obj)
{
    auto* self = static_cast<WuiElement*>(list->data);
    if (self->m_slots.contains(obj))
        return;
    if (auto* el = qobject_cast<WuiElement*>(obj)) {
        if (WuiElement* old = el->m_parentElement; old && old->m_slots.removeAll(el)) {
            disconnect(el, &QObject::destroyed, old, &WuiElement::childGone);
            old->rebuildChildren();        // one parent at a time
        }
        self->m_slots.append(el);
        // No setParent() here: this runs mid-creation inside the QML object
        // creator, which owns parenting (the DBus export lesson). A destroyed
        // child is dropped from the list instead.
        connect(el, &QObject::destroyed, self, &WuiElement::childGone);
        self->rebuildChildren();
    } else if (auto* r = qobject_cast<WuiSlot*>(obj)) {
        self->m_slots.append(r);
        r->setHost(self);
        self->rebuildChildren();
    } else {
        self->m_resources.append(obj);
        connect(obj, &QObject::destroyed, self, &WuiElement::childGone);
    }
}

qsizetype WuiElement::dataCount(QQmlListProperty<QObject>* list)
{
    auto* self = static_cast<WuiElement*>(list->data);
    return self->m_slots.size() + self->m_resources.size();
}

QObject* WuiElement::dataAt(QQmlListProperty<QObject>* list, qsizetype i)
{
    auto* self = static_cast<WuiElement*>(list->data);
    if (i < self->m_slots.size())
        return self->m_slots.at(i);
    return self->m_resources.value(i - self->m_slots.size());
}

void WuiElement::rebuildChildren()
{
    QList<WuiElement*> next;
    QHash<WuiElement*, WuiSlot*> bySlot;
    for (QObject* s : std::as_const(m_slots)) {
        if (auto* r = qobject_cast<WuiSlot*>(s)) {
            for (WuiElement* d : r->items()) {
                d->m_parentElement = this;
                next.append(d);
                bySlot.insert(d, r);       // §9.18a: the registry's route lookup
            }
        } else {
            auto* el = static_cast<WuiElement*>(s);
            el->m_parentElement = this;
            next.append(el);
        }
    }
    m_childSlot = bySlot;
    if (next == m_children)
        return;
    m_children = next;
    if (m_complete)
        emit childElementsChanged();
}

void WuiElement::dropSlot(WuiSlot* r)
{
    if (m_slots.removeAll(r))
        rebuildChildren();
}

void WuiElement::childGone(QObject* child)
{
    // Called from ~QObject: the object is no longer a WuiElement, so it is
    // matched by address only, and dropped from the slots BEFORE the
    // re-expansion casts anything.
    m_resources.removeAll(child);
    if (m_slots.removeAll(child))
        rebuildChildren();
}

QObject* WuiElement::findPage() const
{
    const WuiElement* root = this;
    while (root->m_parentElement)
        root = root->m_parentElement;
    return qobject_cast<WuiPage*>(const_cast<WuiElement*>(root));
}

void WuiElement::focus()
{
    m_focusRequested = true;
    WuiElement* root = this;
    while (root->m_parentElement)
        root = root->m_parentElement;
    if (auto* page = qobject_cast<WuiPage*>(root))
        page->deliverFocus(this);
}

void WuiElement::showModal()
{
    requestModal(true);
}

void WuiElement::close()
{
    requestModal(false);
}

void WuiElement::requestModal(bool show)
{
    if (m_tag != QLatin1String("dialog")) {
        if (!m_modalWarned) {
            m_modalWarned = true;
            qWarning("Wui: showModal()/close() are for <dialog> elements (tag is '%s')",
                     qPrintable(m_tag));
        }
        return;
    }
    m_modalRequested = show ? 1 : 0;
    WuiElement* root = this;
    while (root->m_parentElement)
        root = root->m_parentElement;
    if (auto* page = qobject_cast<WuiPage*>(root))
        page->deliverModal(this, show);
}

void WuiElement::push(const QString& name, const QVariant& data, int viewer)
{
    if (m_pushes.size() >= kMaxWaitingPushes) {
        if (!std::exchange(m_pushWarned, true))
            qWarning("Wui: push('%s') dropped — %d wait for this element to be shown",
                     qPrintable(name), kMaxWaitingPushes);
        return;
    }
    m_pushes.append({name, data, viewer});
    WuiElement* root = this;
    while (root->m_parentElement)
        root = root->m_parentElement;
    if (auto* page = qobject_cast<WuiPage*>(root))
        page->deliverPushes(this);
}

// Qt can hold its connection lock here (a receiver that is being destroyed), so
// nothing may react before the event loop runs. One event for a batch.
void WuiElement::announceHandlers()
{
    if (m_watched && !std::exchange(m_announcing, true))
        QCoreApplication::postEvent(this, new QEvent(kHandlersEvent));
}

bool WuiElement::event(QEvent* e)
{
    if (e->type() != kHandlersEvent)
        return QObject::event(e);
    m_announcing = false;
    if (m_watched)
        emit handlersChanged();
    return true;
}

void WuiElement::componentComplete()
{
    m_complete = true;
}
