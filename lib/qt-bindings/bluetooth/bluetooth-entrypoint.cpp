#include "js-bluetooth-discovery-agent.h"
#include "js-bluetooth-factory.h"
#include "js-gatt-elements.h"
#include "js-gatt-server.h"
#include "js-le-advertisement.h"
#include "js-le-phy.h"
#include "js-pairing-agent.h"
#include "js-low-energy-controller.h"
#include "js-low-energy-service.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// JS door for `require('qore:bluetooth')`. Namespace:
//   QBluetoothDeviceDiscoveryAgent — newQMetaObject (own + inherited Q_ENUMs
//       surface free, quirks #1/#21)
//   Bluetooth — newQObject factory singleton (Bluetooth.central(device))
//   QLowEnergyController / QLowEnergyService — metaobjects registered for
//       their ENUM MIRRORS only (QML_UNCREATABLE; instances come from
//       Bluetooth.central()/controller.createServiceObject())
//   LEAdvertisement, GattServer / GattService / GattCharacteristic /
//       GattDescriptor, PairingAgent, LePhy — newQMetaObject (BlueZ D-Bus elements; the same
//       types as the QML door)
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsBluetoothDiscoveryAgent::setTracker(tracker);
    JsLowEnergyController::setTracker(tracker);
    JsLowEnergyService::setTracker(tracker);
    JsBluezObject::setTracker(tracker);

    QJSValue ns = engine->newObject();
    ns.setProperty(QStringLiteral("QBluetoothDeviceDiscoveryAgent"),
                   engine->newQMetaObject(&JsBluetoothDiscoveryAgent::staticMetaObject));

    auto* factory = new JsBluetoothFactory(engine);
    QQmlEngine::setObjectOwnership(factory, QQmlEngine::CppOwnership);
    ns.setProperty(QStringLiteral("Bluetooth"), engine->newQObject(factory));

    ns.setProperty(QStringLiteral("QLowEnergyController"),
                   engine->newQMetaObject(&JsLowEnergyController::staticMetaObject));
    ns.setProperty(QStringLiteral("QLowEnergyService"),
                   engine->newQMetaObject(&JsLowEnergyService::staticMetaObject));
    ns.setProperty(QStringLiteral("LEAdvertisement"),
                   engine->newQMetaObject(&JsLeAdvertisement::staticMetaObject));
    ns.setProperty(QStringLiteral("GattServer"),
                   engine->newQMetaObject(&JsGattServer::staticMetaObject));
    ns.setProperty(QStringLiteral("GattService"),
                   engine->newQMetaObject(&JsGattService::staticMetaObject));
    ns.setProperty(QStringLiteral("GattCharacteristic"),
                   engine->newQMetaObject(&JsGattCharacteristic::staticMetaObject));
    ns.setProperty(QStringLiteral("GattDescriptor"),
                   engine->newQMetaObject(&JsGattDescriptor::staticMetaObject));
    ns.setProperty(QStringLiteral("PairingAgent"),
                   engine->newQMetaObject(&JsPairingAgent::staticMetaObject));
    ns.setProperty(QStringLiteral("LePhy"),
                   engine->newQMetaObject(&JsLePhy::staticMetaObject));
    return ns;
}
