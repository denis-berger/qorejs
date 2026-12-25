#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQmlListProperty>

// The children of a Gatt* element, from a QML document, from add...() or from a
// script's push(). A script may destroy one at any time, also while BlueZ reads the
// tree, so a child that goes leaves the list by itself. A member of its `owner`.
template <class Child>
class GattChildren {
public:
    explicit GattChildren(QObject* owner) : m_owner(owner) {}

    const QList<Child*>& list() const { return m_list; }

    // A child made with `new` is JavaScript-owned: without a parent the garbage
    // collector would take it out of the tree.
    void add(Child* child)
    {
        if (insert(child) && !child->parent())
            child->setParent(m_owner);
    }

    QQmlListProperty<Child> property()
    {
        return QQmlListProperty<Child>(m_owner, this, &append, &count, &at, &clear);
    }

private:
    bool insert(Child* child)
    {
        if (!child || m_list.contains(child))
            return false;
        m_list.append(child);
        QObject::connect(child, &QObject::destroyed, m_owner,
                         [this, child] { m_list.removeAll(child); });
        return true;
    }

    static GattChildren* self(QQmlListProperty<Child>* p)
    {
        return static_cast<GattChildren*>(p->data);
    }

    // Null when the engine does not know the element type (a push() from a script
    // that never imported Qore.Bluetooth). Runs while a QML document is being
    // created, too early for setParent().
    static void append(QQmlListProperty<Child>* p, Child* child)
    {
        if (!self(p)->insert(child))
            return;
        QObject* owner = p->object;
        QMetaObject::invokeMethod(child, [child, owner = QPointer<QObject>(owner)] {
            if (owner && !child->parent())
                child->setParent(owner);
        }, Qt::QueuedConnection);
    }
    static qsizetype count(QQmlListProperty<Child>* p) { return self(p)->m_list.size(); }
    static Child* at(QQmlListProperty<Child>* p, qsizetype i) { return self(p)->m_list.value(i); }
    static void clear(QQmlListProperty<Child>* p) { self(p)->m_list.clear(); }

    QObject* m_owner;
    QList<Child*> m_list;
};
