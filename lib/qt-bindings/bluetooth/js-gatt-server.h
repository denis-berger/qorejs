#pragma once

#include <QHash>
#include <QPointer>
#include <QQmlListProperty>
#include <QSet>
#include <QStringList>

#include "gatt-children.h"
#include "js-bluez-object.h"

class JsGattAttribute;
class JsGattService;

// A GATT server, registered with BlueZ's GattManager1: Qt's peripheral on BlueZ tells of no
// connection, no subscription and no read. The rules are those of lib/bluez-gatt.js
// (plans/025-bluetooth.md). It does not advertise, that takes an LEAdvertisement.
//
// connectionChanged() reports Device1.Connected on the adapter, for any link, also one that this
// host opened. `connections` has those from before the registration too. When bluetoothd goes, so do
// the links and the subscriptions.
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

signals:
    void connectionChanged(const QString& address, bool connected);
    void connectionsChanged();

protected:
    QString validate() const override;
    bool exportObjects(QString* err) override;
    void unexportObjects() override;
    QList<QDBusMessage> registerCalls() const override;
    QDBusMessage unregisterCall() const override;
    QString introspectXml(const QString& path) const override;
    bool handleCall(const QDBusMessage& msg, const QDBusConnection& conn) override;
    void stateChanged() override;

private slots:
    void onPropertiesChanged(const QDBusMessage& msg);
    void onInterfacesAdded(const QDBusMessage& msg);
    void onManagedObjects(const QDBusMessage& msg);

private:
    QVariant managedObjects() const;
    bool isDevice(const QString& path) const;
    void report(const QString& devicePath, bool connected);
    QString bluezService() const;

    GattChildren<JsGattService> m_services { this };
    // Weak: a script may destroy an element BlueZ still knows.
    QHash<QString, QPointer<QObject>> m_byPath;
    QStringList m_connections;
};
