#include "js-low-energy-descriptor.h"

JsLowEnergyDescriptor::JsLowEnergyDescriptor(const QLowEnergyDescriptor& d,
                                             QObject* parent)
    : QObject(parent)
    , m_desc(d)
    , m_value(d.value())
{
}

void JsLowEnergyDescriptor::refresh(const QLowEnergyDescriptor& d,
                                    const QByteArray& value)
{
    m_desc = d;
    m_value = value;
}

QString JsLowEnergyDescriptor::uuid() const   { return m_desc.uuid().toString(); }
QString JsLowEnergyDescriptor::name() const   { return m_desc.name(); }
bool    JsLowEnergyDescriptor::isValid() const{ return m_desc.isValid(); }
QByteArray JsLowEnergyDescriptor::value() const { return m_value; }

int  JsLowEnergyDescriptor::type() const       { return int(m_desc.type()); }

#include "js-low-energy-descriptor.moc"
