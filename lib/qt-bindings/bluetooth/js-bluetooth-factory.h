#pragma once

#include <QObject>
#include <QtQmlIntegration>

// The `Bluetooth` singleton, for Qt's static QLowEnergyController::createCentral(): V4 calls no
// static functions of a class.
class JsBluetoothFactory : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Bluetooth)
    QML_SINGLETON

public:
    explicit JsBluetoothFactory(QObject* parent = nullptr);

    // `device` is a JsBluetoothDevice, `adapterAddress` a local adapter or "" (BlueZ only). A
    // TypeError for anything else. The controller belongs to the script.
    Q_INVOKABLE QObject* central(QObject* device,
                                 const QString& adapterAddress = QString());
};
