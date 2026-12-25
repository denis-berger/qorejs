#include "js-bluetooth-factory.h"

#include "central-util.h"
#include "js-bluetooth-device.h"
#include "js-low-energy-controller.h"

JsBluetoothFactory::JsBluetoothFactory(QObject* parent)
    : QObject(parent)
{
}

QObject* JsBluetoothFactory::central(QObject* device,
                                     const QString& adapterAddress)
{
    auto* info = qobject_cast<JsBluetoothDevice*>(device);
    if (!info || !info->isValid()) {
        CentralUtil::throwTypeError(this, QStringLiteral("Bluetooth.central: first argument must "
                                                         "be a device from a discovery agent"));
        return nullptr;
    }
    const auto adapter = CentralUtil::adapterArg(this, adapterAddress);
    return adapter ? new JsLowEnergyController(info->info(), *adapter, nullptr) : nullptr;
}
