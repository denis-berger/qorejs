#pragma once

#include <QJSValue>
#include <QObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>

namespace tui {

// The script's value of `obj`, for a member of `owner` as long as it uses it. The garbage collector
// does not see a C++ pointer, so an object made with createObject(null) would be deleted while it
// is in use. Keep the pointer in a QPointer: destroy() still deletes it.
inline QJSValue holdForScript(const QObject* owner, QObject* obj)
{
    QQmlEngine* engine = obj ? qmlEngine(owner) : nullptr;
    return engine ? engine->toScriptValue(obj) : QJSValue();
}

// Where to create `component`: in the context it was declared in, or for one from
// Qt.createComponent() in that of `owner`.
inline QQmlContext* contextFor(const QQmlComponent* component, const QObject* owner)
{
    if (QQmlContext* declared = qmlContext(component))
        return declared;
    if (QQmlContext* creation = component->creationContext())
        return creation;
    return qmlContext(owner);
}

} // namespace tui
