#pragma once

#include <QBluetoothDeviceDiscoveryAgent>
#include <QObject>
#include <QtQmlIntegration>

#include "gc-pin.h"

class EventTracker;
class JsBluetoothDevice;

// QBluetoothDeviceDiscoveryAgent wrapper — SUBCLASS (unlike the GATT
// classes), so its Q_ENUMs and the finished()/canceled()/errorOccurred()
// signals are inherited and JS-connectable as-is (quirk #1; JsProcess
// precedent for inherited errorOccurred).
//
// The two value-type-arg signals CANNOT cross to JS (QBluetoothDeviceInfo
// has no V4 conversion), so they are intercepted and re-emitted under new
// names with QObject handles — a documented naming deviation:
//   deviceDiscovered(info)  ->  deviceFound(JsBluetoothDevice*)
//   deviceUpdated(info,f)   ->  deviceUpdated(JsBluetoothDevice*, int f)
// A device has one handle for the time of a scan, parented to the agent and refreshed
// before every re-emission. The next start() lets go of them: phones change their
// address all the time, so a scanner that ran for weeks would keep one for each. A
// handle a script still holds stays as it was.
//
// Forwarders are mandatory for everything but the ctors: start/stop are
// base slots (quirk #20) and the rest are plain publics (quirk #16).
class JsBluetoothDiscoveryAgent : public QBluetoothDeviceDiscoveryAgent {
    Q_OBJECT
    QML_NAMED_ELEMENT(BluetoothDeviceDiscoveryAgent)

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE explicit JsBluetoothDiscoveryAgent(QObject* parent = nullptr);
    Q_INVOKABLE explicit JsBluetoothDiscoveryAgent(const QString& adapterAddress,
                                                   QObject* parent = nullptr);
    ~JsBluetoothDiscoveryAgent() override;

    // methods < 0 -> start() (Qt's platform-maximum overload); else the
    // DiscoveryMethods bits (LowEnergyMethod = 0x2).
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
    void retainTracker();
    void releaseTracker();
    void forgetDevices();
    JsBluetoothDevice* handleFor(const QBluetoothDeviceInfo& info);

    QHash<QString, JsBluetoothDevice*> m_devices;
    QString m_adapterAddress;       // as given, checked by start()
    bool m_retained = false;
    GcPin m_gcPin;

    static thread_local EventTracker* s_tracker;
};
