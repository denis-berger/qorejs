#pragma once

#include <QObject>
#include <QtQmlIntegration>

class QJSEngine;

// The `Bluetooth` singleton — the JS-side stand-in for Qt's static
// QLowEnergyController::createCentral() (V4 cannot dispatch static
// Q_INVOKABLEs through newQMetaObject). Registered via newQObject (quirk
// #21-safe: this class carries no enums; the enum-bearing metaobjects ride
// alongside in the namespace).
class JsBluetoothFactory : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Bluetooth)
    QML_SINGLETON

public:
    explicit JsBluetoothFactory(QObject* parent = nullptr);

    // device must be a JsBluetoothDevice from a discovery agent's
    // deviceFound/deviceUpdated/discoveredDevices. adapterAddress ("", or
    // a local adapter address — a BlueZ-only feature) picks the local
    // adapter. Throws TypeError on anything else; returns an UNPARENTED
    // JsLowEnergyController* the script owns (GcPin protects it while
    // connected, so GC cannot eat it mid-conversation).
    Q_INVOKABLE QObject* central(QObject* device,
                                 const QString& adapterAddress = QString());

private:
    QJSEngine* jsEngine() const;
};
