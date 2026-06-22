#include "js-dbus-interface.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// JS door for `require('qore:dbus')`. Builds a namespace with the QDBusInterface
// constructor and wires the tracker/engine the wrapper needs for async calls.
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsDBusInterface::setTracker(tracker);
    JsDBusInterface::setEngine(engine);

    QJSValue ns = engine->newObject();
    ns.setProperty(QStringLiteral("QDBusInterface"),
                   engine->newQMetaObject(&JsDBusInterface::staticMetaObject));
    return ns;
}
