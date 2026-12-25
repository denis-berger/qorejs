#pragma once

#include <QDBusVirtualObject>
#include <QHash>
#include <QPointer>
#include <QQmlListProperty>
#include <QSet>
#include <QStringList>

#include "gatt-children.h"
#include "js-bluez-object.h"

class JsGattAttribute;
class JsGattServer;
class JsGattService;

// The exported tree: one virtual object on the root path with SubPath, so
// every service / characteristic / descriptor path dispatches here.
class JsGattServerObject : public QDBusVirtualObject {
    Q_OBJECT
public:
    explicit JsGattServerObject(JsGattServer* owner);
    QString introspect(const QString& path) const override;
    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& conn) override;

private:
    JsGattServer* m_owner;
};

// GattServer — a BLE GATT server (peripheral) straight through BlueZ D-Bus:
// a GATT application registered with the adapter's GattManager1. Qt 6.8's
// peripheral role on BlueZ reports no connect, no subscribe and no per-read
// event. Same rules as lib/bluez-gatt.js (plans/025-bluetooth.md). Advertise it
// with an LEAdvertisement (type "peripheral", serviceUuids).
//
//   GattServer {
//       active: true
//       onConnectionChanged: (address, connected) => ...
//       GattService { uuid: "fff0"; GattCharacteristic { ... } }
//   }
//
// `active` / `registered` / errorOccurred: JsBluezObject. The tree (see
// js-gatt-elements.h) is exported when it registers; services added later
// wait for the next registration. connectionChanged reports Device1
// Connected on this adapter — any link, also one this host opened as a
// central; a phone's fresh random address arrives as InterfacesAdded.
// `connections` lists the connected addresses, those from before the server
// registered included. When bluetoothd goes, so do the links and the
// subscriptions: `connections` is empty then and `notifying` false.
class JsGattServer : public JsBluezObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(GattServer)
    Q_PROPERTY(QQmlListProperty<JsGattService> services READ services)
    Q_PROPERTY(QStringList connections READ connections NOTIFY connectionsChanged)
    Q_CLASSINFO("DefaultProperty", "services")

public:
    Q_INVOKABLE explicit JsGattServer(QObject* parent = nullptr);
    ~JsGattServer() override;

    QQmlListProperty<JsGattService> services();
    Q_INVOKABLE void addService(JsGattService* service);
    QStringList connections() const { return m_connections; }

    // For the exported object.
    bool isRoot(const QString& path) const { return path == this->path(); }
    QObject* objectAt(const QString& path) const { return m_byPath.value(path); }
    QVariant managedObjects() const;
    QString introspectXml(const QString& path) const;

signals:
    void connectionChanged(const QString& address, bool connected);
    void connectionsChanged();

protected:
    QString validate() const override;
    bool exportObjects(QString* err) override;
    void unexportObjects() override;
    QList<QDBusMessage> registerCalls() const override;
    QDBusMessage unregisterCall() const override;
    void stateChanged() override;

private slots:
    void onPropertiesChanged(const QDBusMessage& msg);
    void onInterfacesAdded(const QDBusMessage& msg);
    void onManagedObjects(const QDBusMessage& msg);

private:
    bool isDevice(const QString& path) const;
    void report(const QString& devicePath, bool connected);
    QString bluezService() const;

    GattChildren<JsGattService> m_services { this };
    // Weak: a script may destroy an element BlueZ still knows.
    QHash<QString, QPointer<QObject>> m_byPath;
    QStringList m_connections;
    JsGattServerObject* m_object = nullptr;
};
