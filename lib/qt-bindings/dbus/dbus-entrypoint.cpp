#include "js-dbus-connection.h"
#include "js-dbus-interface.h"
#include "js-dbus-variant.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// The door of require("qore:dbus"), found by name (lib/qore-runtime/native-bindings.cpp).
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsDBusInterface::setTracker(tracker);
    JsDBusConnection::setTracker(tracker);

    QJSValue ns = engine->newObject();
    ns.setProperty(QStringLiteral("QDBusInterface"),
                   engine->newQMetaObject(&JsDBusInterface::staticMetaObject));
    ns.setProperty(QStringLiteral("QDBusVariant"),
                   engine->newQMetaObject(&JsDBusVariant::staticMetaObject));
    ns.setProperty(QStringLiteral("DBusConnection"),
                   engine->newQMetaObject(&JsDBusConnection::staticMetaObject));
    return ns;
}
