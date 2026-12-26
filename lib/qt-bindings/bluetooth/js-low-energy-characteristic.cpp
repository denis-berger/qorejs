#include "js-low-energy-characteristic.h"

#include "js-args.h"
#include "js-low-energy-descriptor.h"
#include "js-low-energy-service.h"

#include <QQmlEngine>

JsLowEnergyCharacteristic::JsLowEnergyCharacteristic(const QLowEnergyCharacteristic& c,
                                                     JsLowEnergyService* service)
    : QObject(service)
    , m_char(c)
    , m_value(c.value())
    , m_service(service)
{
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
}

void JsLowEnergyCharacteristic::refresh(const QByteArray& value)
{
    m_value = value;
    emit valueChanged();
}

QString JsLowEnergyCharacteristic::uuid() const { return m_char.uuid().toString(); }
QString JsLowEnergyCharacteristic::name() const { return m_char.name(); }
bool    JsLowEnergyCharacteristic::isValid() const { return m_char.isValid(); }
QByteArray JsLowEnergyCharacteristic::value() const { return toScript(m_value); }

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
    const auto descs = m_char.descriptors();
    for (const auto& d : descs)
        if (auto* h = m_service->handleOf(d))
            out.append(QVariant::fromValue(h));
    return out;
}

QObject* JsLowEnergyCharacteristic::descriptor(const QString& uuid) const
{
    return m_service->handleOf(m_char.descriptor(QBluetoothUuid(uuid)));
}

QObject* JsLowEnergyCharacteristic::cccd() const
{
    return m_service->handleOf(m_char.clientCharacteristicConfiguration());
}
