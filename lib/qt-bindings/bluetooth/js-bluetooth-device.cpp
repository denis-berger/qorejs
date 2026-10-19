#include "js-bluetooth-device.h"

#include <QBluetoothAddress>
#include <QBluetoothUuid>
#include <QVariant>

JsBluetoothDevice::JsBluetoothDevice(const QBluetoothDeviceInfo& info,
                                     QObject* parent)
    : QObject(parent)
    , m_info(info)
{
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

QString JsBluetoothDevice::key() const
{
    // On Linux the address is valid for LE devices; the uuid is the
    // cross-platform identity. Either way: one stable key per device.
    return m_info.address().isNull()
               ? m_info.deviceUuid().toString()
               : m_info.address().toString();
}

QString JsBluetoothDevice::name() const      { return m_info.name(); }
QString JsBluetoothDevice::address() const   { return m_info.address().toString(); }
QString JsBluetoothDevice::deviceUuid() const{ return m_info.deviceUuid().toString(); }
int     JsBluetoothDevice::rssi() const      { return m_info.rssi(); }
bool    JsBluetoothDevice::isValid() const   { return m_info.isValid(); }

// Values are HEX STRINGS, not ArrayBuffers: a QByteArray nested inside a
// QVariant does not reliably auto-convert at the V4 boundary (the
// binary-data rule covers direct returns/signal args only), and advertising
// payloads are short binary blobs a hex rendering serves better anyway.
// Duplicate company ids are last-wins (Qt's QMultiHash flattening).
QVariantMap JsBluetoothDevice::manufacturerData() const
{
    QVariantMap out;
    const auto md = m_info.manufacturerData();
    for (auto it = md.cbegin(); it != md.cend(); ++it)
        out.insert(QString::number(it.key()),
                   QVariant(QString::fromLatin1(it.value().toHex())));
    return out;
}

// Same shape as manufacturerData(): a QByteArray nested in a QVariantMap
// does not reliably reach JS as an ArrayBuffer, so values are hex.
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

#include "js-bluetooth-device.moc"
