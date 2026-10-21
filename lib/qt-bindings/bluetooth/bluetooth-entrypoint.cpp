#include "js-bluetooth-discovery-agent.h"
#include "js-bluetooth-factory.h"
#include "js-le-advertisement.h"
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
//   LEAdvertisement — newQMetaObject (beacon over BlueZ D-Bus; the same
//       element as the QML door)
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsBluetoothDiscoveryAgent::setTracker(tracker);
    JsLowEnergyController::setTracker(tracker);
    JsLowEnergyService::setTracker(tracker);
    JsLeAdvertisement::setTracker(tracker);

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
    return ns;
}
