#pragma once

#include <QBluetoothDeviceInfo>
#include <QObject>
#include <QVariantMap>

// A discovered device, for the signals of the discovery agent: a QBluetoothDeviceInfo cannot cross
// to JS. The agent keeps it up to date while the scan that found it runs; `updated` tells a binding
// on `rssi`.
class JsBluetoothDevice : public QObject {
    Q_OBJECT
    // Properties: a plain method of an emitted QObject cannot be seen from JS (quirk #16).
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

    // Names a device within a scan: the address when there is one, else the uuid.
    static QString keyOf(const QBluetoothDeviceInfo& info);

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
