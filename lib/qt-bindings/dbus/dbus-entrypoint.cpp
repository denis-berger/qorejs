#include "js-dbus-connection.h"
#include "js-dbus-interface.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// JS door for `require('qore:dbus')`. Builds a namespace with the
// QDBusInterface client constructor and the DBusConnection service-side
// export (which the declarative DBusObject/DBusMethod types also ride on,
// via their QML_NAMED_ELEMENTs), and wires the tracker/engine both need.
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsDBusInterface::setTracker(tracker);
    JsDBusInterface::setEngine(engine);
    JsDBusConnection::setTracker(tracker);
    JsDBusConnection::setEngine(engine);

    QJSValue ns = engine->newObject();
    ns.setProperty(QStringLiteral("QDBusInterface"),
                   engine->newQMetaObject(&JsDBusInterface::staticMetaObject));
    ns.setProperty(QStringLiteral("DBusConnection"),
                   engine->newQMetaObject(&JsDBusConnection::staticMetaObject));
    return ns;
}
