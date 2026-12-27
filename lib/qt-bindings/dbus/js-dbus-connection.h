#pragma once

#include <QDBusConnection>
#include <QJSValue>
#include <QObject>
#include <QQmlListProperty>
#include <QtQmlIntegration>

#include <optional>

#include "gc-pin.h"
#include "js-dbus-object.h"

class EventTracker;
class QQmlEngine;
class JsDBusObjectQml;

// JS-facing D-Bus connection wrapper: service-side object export plus
// optional well-known-name registration. Wraps the SHARED Qt bus handle
// (QDBusConnection::sessionBus()/systemBus()) — two DBusConnection instances
// for the same bus name are the same underlying connection; a well-known
// name can only be registered once per bus (registerService returns the
// bus's verdict).
//
// exportObject(path, descriptor) registers a virtual D-Bus object at `path`
// whose methods dispatch to JS. Descriptor shape:
//
//   {
//     interface: "org.bluez.Agent1",        // required
//     methods: {
//       RequestPasskey: { in: "o", out: "u", call(dev) { return "123456"; } },
//       Cancel:         { call() {} }
//     }
//   }
//
// `in`/`out` are D-Bus signature strings, one complete type per argument/
// return value, containers included (`a{sv}`, `ay`); unix fds are refused.
// Optional `properties` (see js-dbus-object.h) and `objectManager: true`
// (answer GetManagedObjects for the exports below this path; `interface`
// then defaults to org.freedesktop.DBus.ObjectManager). Returns a
// JsDBusObject handle (`.path`, `.unregister()`,
// `.isRegistered()`). A `bus` that is neither "session" nor "system" is not
// connected, and lastError() says why. Descriptor violations are TypeErrors (programmer
// errors); runtime conditions (path taken, bus down) also throw, carrying
// the connection's lastError().
//
// Declarative QML face: DBusConnection { DBusObject { DBusMethod {...} } }
// (see js-dbus-declarative.h) — children register themselves on completion.
//
// Stays on the thread that made it: the tracker is thread_local and the QJSValue
// callbacks belong to one engine (quirks #22/#24).
class JsDBusConnection : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(DBusConnection)
    Q_PROPERTY(QString bus READ bus WRITE setBus)
    Q_PROPERTY(QQmlListProperty<JsDBusObjectQml> objects READ objects)
    Q_CLASSINFO("DefaultProperty", "objects")

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE explicit JsDBusConnection(
        const QString& bus = QStringLiteral("session"));
    ~JsDBusConnection() override;

    Q_INVOKABLE bool    isConnected() const;
    Q_INVOKABLE QString lastError() const;
    Q_INVOKABLE QString baseService() const;
    Q_INVOKABLE bool    registerService(const QString& name);
    Q_INVOKABLE bool    unregisterService(const QString& name);
    Q_INVOKABLE QObject* exportObject(const QString& path,
                                      const QJSValue& descriptor);
    // Wildcard-capable signal subscription: empty service/path match any
    // sender/object. callback(argsArray, objectPath, message). Returns a handle with
    // unsubscribe(), or null when the match was refused. A subscription keeps this
    // object, not the process.
    Q_INVOKABLE QObject* subscribe(const QString& service, const QString& path,
                                   const QString& interface, const QString& member,
                                   const QJSValue& callback);

    QString bus() const { return m_busName; }
    void setBus(const QString& name);
    QQmlListProperty<JsDBusObjectQml> objects();

    // Shared registration entry for both faces. Validates names/signatures,
    // creates the virtual object + handle, registers on the bus. Returns
    // nullptr and fills `errMsg` on failure (no throw — callers decide how
    // to report: JS descriptor path throws, QML face qWarnings).
    JsDBusObject* registerExport(const QString& path, const QString& interface,
                                 const QList<JsDBusVirtualObject::Method>& methods,
                                 QString* errMsg,
                                 const QList<JsDBusVirtualObject::Property>& properties = {},
                                 bool objectManager = false,
                                 const JsDBusVirtualObject::SignalTypes& signalTypes = {});

    // The bus of m_busName, opened on first use: a QML document sets `bus` after
    // the constructor.
    const QDBusConnection& connection() const;
    void decExported();

private:
    void incExported();
    // An export or a subscription begins or ends: this object is pinned meanwhile.
    void hold();
    void letGo();

    QString m_busName;
    mutable std::optional<QDBusConnection> m_conn;
    mutable QString m_busError;     // why there is none of that name
    int  m_exported = 0;
    int  m_holds = 0;
    bool m_retained = false;
    GcPin m_pin;
    QList<JsDBusObjectQml*> m_qmlObjects;

    static thread_local EventTracker* s_tracker;
};
