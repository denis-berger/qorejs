#include "js-serial-port.h"
#include "js-serial-port-info.h"
#include "register-util.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// The door of require("qore:serial"), found by name (lib/qore-runtime/native-bindings.cpp).
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsSerialPort::setTracker(tracker);

    QJSValue ns = engine->newObject();

    ns.setProperty(QStringLiteral("QSerialPort"),
                   engine->newQMetaObject(&JsSerialPort::staticMetaObject));

    auto* info = new JsSerialPortInfo(engine);
    QQmlEngine::setObjectOwnership(info, QQmlEngine::CppOwnership);
    ns.setProperty(QStringLiteral("QSerialPortInfo"), engine->newQObject(info));

    return ns;
}
