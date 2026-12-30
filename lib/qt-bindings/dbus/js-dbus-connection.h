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

// A bus, to export objects on and to listen to. It is Qt's shared handle: two of these for one bus
// are one connection to its peers. With a `bus` other than "session" and "system" it is not
// connected, and lastError() says why.
//
// exportObject(path, descriptor): docs/qorejs/06-qore-namespace.md, "Service-side export". It throws
// for a wrong descriptor, a path that is taken and a bus that is down. QML declares the same with
// js-dbus-declarative.h.
//
// Stays on the thread that made it: the tracker is thread_local, the callbacks belong to one engine.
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
    // callback(args, path, message); an empty service or path matches any. Returns a handle with
    // unsubscribe(), or null when the match was refused. A subscription keeps this object, not the
    // process.
    Q_INVOKABLE QObject* subscribe(const QString& service, const QString& path,
                                   const QString& interface, const QString& member,
                                   const QJSValue& callback);

    QString bus() const { return m_busName; }
    void setBus(const QString& name);
    QQmlListProperty<JsDBusObjectQml> objects();

    // The export for JS and QML. Null with `errMsg` on failure: JS throws it, QML warns.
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
