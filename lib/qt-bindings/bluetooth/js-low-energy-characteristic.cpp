#include "js-low-energy-characteristic.h"

#include "js-low-energy-descriptor.h"
#include "js-low-energy-service.h"

JsLowEnergyCharacteristic::JsLowEnergyCharacteristic(
    const QLowEnergyCharacteristic& c, JsLowEnergyService* service,
    QObject* parent)
    : QObject(parent)
    , m_char(c)
    , m_value(c.value())
    , m_service(service)
{
}

void JsLowEnergyCharacteristic::refresh(const QLowEnergyCharacteristic& c,
                                        const QByteArray& value)
{
    m_char = c;
    m_value = value;
    emit valueChanged();
}

QString JsLowEnergyCharacteristic::uuid() const { return m_char.uuid().toString(); }
QString JsLowEnergyCharacteristic::name() const { return m_char.name(); }
bool    JsLowEnergyCharacteristic::isValid() const { return m_char.isValid(); }
QByteArray JsLowEnergyCharacteristic::value() const { return m_value; }

bool JsLowEnergyCharacteristic::readable() const
{ return m_char.properties() & QLowEnergyCharacteristic::Read; }
bool JsLowEnergyCharacteristic::writable() const
{ return m_char.properties() & QLowEnergyCharacteristic::Write; }
bool JsLowEnergyCharacteristic::writeNoResponse() const
{ return m_char.properties() & QLowEnergyCharacteristic::WriteNoResponse; }
bool JsLowEnergyCharacteristic::notifiable() const
{ return m_char.properties() & QLowEnergyCharacteristic::Notify; }
bool JsLowEnergyCharacteristic::indicating() const
{ return m_char.properties() & QLowEnergyCharacteristic::Indicate; }

int JsLowEnergyCharacteristic::properties() const
{ return int(m_char.properties()); }

QVariantList JsLowEnergyCharacteristic::descriptors() const
{
    QVariantList out;
    if (!m_service)
        return out;
    const auto descs = m_char.descriptors();
    for (const auto& d : descs)
        if (auto* h = m_service->descHandle(d.uuid()))
            out.append(QVariant::fromValue(h));
    return out;
}

QObject* JsLowEnergyCharacteristic::descriptor(const QString& uuid) const
{
    return m_service ? m_service->descHandle(QBluetoothUuid(uuid)) : nullptr;
}

QObject* JsLowEnergyCharacteristic::cccd() const
{
    if (!m_service)
        return nullptr;
    const QLowEnergyDescriptor d = m_char.clientCharacteristicConfiguration();
    return d.isValid() ? m_service->descHandle(d.uuid()) : nullptr;
}

#include "js-low-energy-characteristic.moc"
