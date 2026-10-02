#include "wui-element.h"

WuiElement::WuiElement(QObject* parent) : QObject(parent) {}

WuiElement::~WuiElement()
{
    // A child outliving this element (reparented elsewhere) must not keep a
    // dangling parent pointer.
    for (WuiElement* c : std::as_const(m_children))
        if (c->m_parentElement == this)
            c->m_parentElement = nullptr;
}

QQmlListProperty<QObject> WuiElement::data()
{
    return {this, this, &appendData, &dataCount, &dataAt, nullptr};
}

void WuiElement::appendData(QQmlListProperty<QObject>* list, QObject* obj)
{
    auto* self = static_cast<WuiElement*>(list->data);
    if (auto* el = qobject_cast<WuiElement*>(obj)) {
        if (self->m_children.contains(el))
            return;
        self->m_children.append(el);
        el->m_parentElement = self;
        // No setParent() here: this runs mid-creation inside the QML object
        // creator, which owns parenting (the DBus export lesson). A destroyed
        // child is dropped from the list instead.
        connect(el, &QObject::destroyed, self, &WuiElement::childGone);
        if (self->m_complete)
            emit self->childElementsChanged();
    } else {
        self->m_resources.append(obj);
    }
}

qsizetype WuiElement::dataCount(QQmlListProperty<QObject>* list)
{
    auto* self = static_cast<WuiElement*>(list->data);
    return self->m_children.size() + self->m_resources.size();
}

QObject* WuiElement::dataAt(QQmlListProperty<QObject>* list, qsizetype i)
{
    auto* self = static_cast<WuiElement*>(list->data);
    if (i < self->m_children.size())
        return self->m_children.at(i);
    return self->m_resources.value(i - self->m_children.size());
}

void WuiElement::childGone(QObject* child)
{
    // Called from ~QObject: the object is no longer a WuiElement, compare by
    // address only.
    for (qsizetype i = 0; i < m_children.size(); ++i) {
        if (static_cast<QObject*>(m_children.at(i)) == child) {
            m_children.removeAt(i);
            if (m_complete)
                emit childElementsChanged();
            return;
        }
    }
}

void WuiElement::componentComplete()
{
    m_complete = true;
}
