#include "js-bluetooth-device.h"

#include <QBluetoothAddress>
#include <QBluetoothUuid>
#include <QQmlEngine>
#include <QVariant>

JsBluetoothDevice::JsBluetoothDevice(const QBluetoothDeviceInfo& info,
                                     QObject* parent)
    : QObject(parent)
    , m_info(info)
{
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
}

void JsBluetoothDevice::refresh(const QBluetoothDeviceInfo& info)
{
    m_info = info;
    emit updated();
}

const QBluetoothDeviceInfo& JsBluetoothDevice::info() const
{
    return m_info;
}

QString JsBluetoothDevice::keyOf(const QBluetoothDeviceInfo& info)
{
    return info.address().isNull() ? info.deviceUuid().toString() : info.address().toString();
}

QString JsBluetoothDevice::name() const      { return m_info.name(); }
QString JsBluetoothDevice::address() const   { return m_info.address().toString(); }
QString JsBluetoothDevice::deviceUuid() const{ return m_info.deviceUuid().toString(); }
int     JsBluetoothDevice::rssi() const      { return m_info.rssi(); }
bool    JsBluetoothDevice::isValid() const   { return m_info.isValid(); }

// Hex strings: a QByteArray inside of a QVariantMap does not always reach JS as an ArrayBuffer. Of
// two entries for one company the last one counts, as Qt has it.
QVariantMap JsBluetoothDevice::manufacturerData() const
{
    QVariantMap out;
    const auto md = m_info.manufacturerData();
    for (auto it = md.cbegin(); it != md.cend(); ++it)
        out.insert(QString::number(it.key()),
                   QVariant(QString::fromLatin1(it.value().toHex())));
    return out;
}

QVariantMap JsBluetoothDevice::serviceData() const
{
    QVariantMap out;
    const auto sd = m_info.serviceData();
    for (auto it = sd.cbegin(); it != sd.cend(); ++it)
        out.insert(it.key().toString(),
                   QVariant(QString::fromLatin1(it.value().toHex())));
    return out;
}

QStringList JsBluetoothDevice::serviceUuids() const
{
    QStringList out;
    const auto uuids = m_info.serviceUuids();
    for (const auto& u : uuids)
        out.append(u.toString());
    return out;
}

int JsBluetoothDevice::coreConfigurations() const
{
    return int(m_info.coreConfigurations());
}
