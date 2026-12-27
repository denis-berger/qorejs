#include "js-dbus-connection.h"
#include "js-dbus-interface.h"
#include "js-dbus-variant.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// JS door for `require('qore:dbus')`. Builds a namespace with the
// QDBusInterface client constructor, QDBusVariant and the DBusConnection service-side
// export (which the declarative DBusObject/DBusMethod types also ride on,
// via their QML_NAMED_ELEMENTs), and hands both the tracker.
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
