#pragma once

#include <QJSValue>
#include <QObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>

namespace tui {

// The script's value of `obj`, to keep in a member for as long as `owner` uses
// it. A script owns what it makes with createObject(null), and the garbage
// collector does not see a C++ pointer to it: without this a Theme, a Skin or a
// Component is deleted while it is in use. Keep the pointer itself in a QPointer:
// destroy() still deletes the object.
inline QJSValue holdForScript(const QObject* owner, QObject* obj)
{
    QQmlEngine* engine = obj ? qmlEngine(owner) : nullptr;
    return engine ? engine->toScriptValue(obj) : QJSValue();
}

// The context to create `component` in: the one it was declared in. A component
// from Qt.createComponent() was declared in none, and gets that of `owner`.
inline QQmlContext* contextFor(const QQmlComponent* component, const QObject* owner)
{
    if (QQmlContext* declared = qmlContext(component))
        return declared;
    if (QQmlContext* creation = component->creationContext())
        return creation;
    return qmlContext(owner);
}

} // namespace tui
