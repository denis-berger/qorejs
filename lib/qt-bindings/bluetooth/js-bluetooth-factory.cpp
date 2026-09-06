#include "js-bluetooth-factory.h"

#include "js-bluetooth-device.h"
#include "js-low-energy-controller.h"

#include <QJSEngine>

JsBluetoothFactory::JsBluetoothFactory(QObject* parent)
    : QObject(parent)
{
}

QJSEngine* JsBluetoothFactory::jsEngine() const
{
    return qobject_cast<QJSEngine*>(parent());
}

QObject* JsBluetoothFactory::central(QObject* device,
                                     const QString& adapterAddress)
{
    auto* info = qobject_cast<JsBluetoothDevice*>(device);
    if (!info || !info->isValid()) {
        if (QJSEngine* e = jsEngine())
            e->throwError(QJSValue::TypeError,
                          QStringLiteral("Bluetooth.central: first argument must "
                                         "be a device from a discovery agent"));
        return nullptr;
    }

    return new JsLowEnergyController(info->info(),
                                     QBluetoothAddress(adapterAddress), nullptr);
}

#include "js-bluetooth-factory.moc"
