#include "js-serial-port.h"
#include "js-serial-port-info.h"
#include "register-util.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// JS door for `require('qore:serial')` (the QML door is the declarative
// QML_NAMED_ELEMENT types, registered by qt_add_qml_module). Builds a namespace
// of Q-prefixed constructors WITHOUT touching the engine global object, and
// wires the auto-quit tracker so an open port keeps the host loop alive.
//
// extern "C" + default visibility so the require loader can resolve it by name
// (see lib/qore-runtime/native-bindings.cpp).
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsSerialPort::setTracker(tracker);

    QJSValue ns = engine->newObject();

    // Constructor — newQMetaObject() surfaces the class's own Q_ENUMs
    // (QSerialPort.Baud9600, .ReadWrite, …).
    ns.setProperty(QStringLiteral("QSerialPort"),
                   engine->newQMetaObject(&JsSerialPort::staticMetaObject));

    // Enumerator singleton — newQObject() does NOT surface enums, but it has
    // none; expose the single shared instance.
    auto* info = new JsSerialPortInfo(engine);
    QQmlEngine::setObjectOwnership(info, QQmlEngine::CppOwnership);
    ns.setProperty(QStringLiteral("QSerialPortInfo"), engine->newQObject(info));

    return ns;
}
