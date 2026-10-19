#pragma once

#include <QBluetoothDeviceInfo>
#include <QObject>
#include <QVariantMap>

// Handle for one discovered BLE device. QBluetoothDeviceInfo is a VALUE
// type (value-type rule: wrap as a QObject with a member, never Q_GADGET),
// so it cannot cross to JS as a signal argument — the discovery agent emits
// THESE handles instead (deviceFound/deviceUpdated).
//
// The member is a snapshot; the agent calls refresh() on deviceUpdated so a
// held handle tracks RSSI/manufacturer-data updates. Properties are
// read-only WITHOUT NOTIFY: a scan table reads once per row; live updates
// arrive as the agent's deviceUpdated signal (documented deviation).
class JsBluetoothDevice : public QObject {
    Q_OBJECT
    // Q_PROPERTY, not plain getters: a plain public method is invisible to
    // V4 on a QObject* returned/emitted from C++ (quirk #16).
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString address READ address CONSTANT)
    Q_PROPERTY(QString deviceUuid READ deviceUuid CONSTANT)
    Q_PROPERTY(int rssi READ rssi NOTIFY updated)
    Q_PROPERTY(bool valid READ isValid CONSTANT)

public:
    explicit JsBluetoothDevice(const QBluetoothDeviceInfo& info,
                               QObject* parent = nullptr);

    void refresh(const QBluetoothDeviceInfo& info);
    const QBluetoothDeviceInfo& info() const;   // C++-side only (Bluetooth.central)

    // Stable cache key: the address when there is one, else the uuid.
    QString key() const;

    QString name() const;
    QString address() const;
    QString deviceUuid() const;
    int     rssi() const;
    bool    isValid() const;

    Q_INVOKABLE QVariantMap manufacturerData() const;  // { "<companyId dec>": hex string }
    Q_INVOKABLE QVariantMap serviceData() const;       // { "<service uuid>": hex string }
    Q_INVOKABLE QStringList serviceUuids() const;
    Q_INVOKABLE int         coreConfigurations() const;

signals:
    // Fired by refresh() when the agent re-reports this device, so a bound
    // rssi/manufacturer-data view can follow a scan (the agent's
    // deviceUpdated signal carries the same handle).
    void updated();

private:
    QBluetoothDeviceInfo m_info;
};
