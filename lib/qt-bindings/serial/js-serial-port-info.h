#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QtQmlIntegration>

// `SerialPortInfo` / `QSerialPortInfo` — host-portable enumeration of the
// serial ports present on the system (pyserial `comports()` / Node
// `SerialPort.list()`). Stateless singleton: no tracker, pure QtSerialPort.
class JsSerialPortInfo : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SerialPortInfo)
    QML_SINGLETON

public:
    explicit JsSerialPortInfo(QObject* parent = nullptr) : QObject(parent) {}

    // Full details for every available port: a JS array of objects with
    // { portName, systemLocation, description, manufacturer, serialNumber,
    //   vendorIdentifier, productIdentifier }. Identifiers are -1 when not
    // reported by the device.
    Q_INVOKABLE QVariantList availablePorts() const;

    // Just the port names (e.g. ["ttyUSB0", "ttyAMA0"]).
    Q_INVOKABLE QStringList availablePortNames() const;
};
