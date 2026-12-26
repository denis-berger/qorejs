#include "js-low-energy-descriptor.h"

#include "js-args.h"

#include <QQmlEngine>

JsLowEnergyDescriptor::JsLowEnergyDescriptor(const QLowEnergyDescriptor& d,
                                             QObject* parent)
    : QObject(parent)
    , m_desc(d)
    , m_value(d.value())
{
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
}

void JsLowEnergyDescriptor::refresh(const QByteArray& value)
{
    m_value = value;
    emit valueChanged();
}

QString JsLowEnergyDescriptor::uuid() const   { return m_desc.uuid().toString(); }
QString JsLowEnergyDescriptor::name() const   { return m_desc.name(); }
bool    JsLowEnergyDescriptor::isValid() const{ return m_desc.isValid(); }
QByteArray JsLowEnergyDescriptor::value() const { return toScript(m_value); }

int  JsLowEnergyDescriptor::type() const       { return int(m_desc.type()); }
