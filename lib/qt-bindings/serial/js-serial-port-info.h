#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QtQmlIntegration>

// The serial ports of this machine, a singleton.
class JsSerialPortInfo : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SerialPortInfo)
    QML_SINGLETON

public:
    explicit JsSerialPortInfo(QObject* parent = nullptr) : QObject(parent) {}

    // [{ portName, systemLocation, description, manufacturer, serialNumber, vendorIdentifier,
    //    productIdentifier }], with -1 for an identifier that the device does not tell.
    Q_INVOKABLE QVariantList availablePorts() const;

    // ["ttyUSB0", "ttyAMA0"]
    Q_INVOKABLE QStringList availablePortNames() const;
};
