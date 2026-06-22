#include "js-serial-port-info.h"

#include <QSerialPortInfo>

QVariantList JsSerialPortInfo::availablePorts() const
{
    QVariantList out;
    const auto ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo& p : ports) {
        QVariantMap m;
        m["portName"]         = p.portName();
        m["systemLocation"]   = p.systemLocation();
        m["description"]      = p.description();
        m["manufacturer"]     = p.manufacturer();
        m["serialNumber"]     = p.serialNumber();
        m["vendorIdentifier"]  = p.hasVendorIdentifier()  ? int(p.vendorIdentifier())  : -1;
        m["productIdentifier"] = p.hasProductIdentifier() ? int(p.productIdentifier()) : -1;
        out.append(m);
    }
    return out;
}

QStringList JsSerialPortInfo::availablePortNames() const
{
    QStringList names;
    const auto ports = QSerialPortInfo::availablePorts();
    names.reserve(ports.size());
    for (const QSerialPortInfo& p : ports)
        names.append(p.portName());
    return names;
}
