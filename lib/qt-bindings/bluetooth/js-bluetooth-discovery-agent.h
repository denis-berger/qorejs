#pragma once

#include <QBluetoothDeviceDiscoveryAgent>
#include <QObject>
#include <QtQmlIntegration>

#include "gc-pin.h"

class EventTracker;
class JsBluetoothDevice;

// A QBluetoothDeviceDiscoveryAgent. Two of its signals carry a value type, which cannot cross to JS;
// they are emitted again with a handle: deviceDiscovered(info) as deviceFound(device),
// deviceUpdated(info, fields) as deviceUpdated(device, fields).
//
// A device has one handle for the time of a scan. The next start() lets go of them: phones change
// their address all the time, so a scanner that ran for weeks would keep one for each. One that a
// script still holds stays as it was.
class JsBluetoothDiscoveryAgent : public QBluetoothDeviceDiscoveryAgent {
    Q_OBJECT
    QML_NAMED_ELEMENT(BluetoothDeviceDiscoveryAgent)

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE explicit JsBluetoothDiscoveryAgent(QObject* parent = nullptr);
    Q_INVOKABLE explicit JsBluetoothDiscoveryAgent(const QString& adapterAddress,
                                                   QObject* parent = nullptr);
    ~JsBluetoothDiscoveryAgent() override;

    // DiscoveryMethods, or less than 0 for all that the platform has.
    Q_INVOKABLE void start(int methods = -1);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void setLowEnergyDiscoveryTimeout(int ms);
    Q_INVOKABLE int  lowEnergyDiscoveryTimeout() const;
    Q_INVOKABLE bool isActive() const;
    Q_INVOKABLE int  error() const;          // inherited Error, as int
    Q_INVOKABLE QString errorString() const;
    Q_INVOKABLE int  supportedDiscoveryMethods() const;
    Q_INVOKABLE QVariantList discoveredDevices() const;   // cached handles

signals:
    void deviceFound(JsBluetoothDevice* device);
    void deviceUpdated(JsBluetoothDevice* device, int updatedFields);

private:
    void wireSignals();
    void retainTracker()  { m_alive.begin(this, s_tracker); }
    void releaseTracker() { m_alive.end(this, s_tracker); }
    void forgetDevices();
    JsBluetoothDevice* handleFor(const QBluetoothDeviceInfo& info);

    QHash<QString, JsBluetoothDevice*> m_devices;
    QString m_adapterAddress;       // as given, checked by start()
    KeepAlive m_alive;          // while a scan runs

    static thread_local EventTracker* s_tracker;
};
