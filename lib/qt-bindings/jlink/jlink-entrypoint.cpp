#include "js-rtt-session.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// JS door for `require('qore:jlink')` (the QML door is the declarative
// QML_NAMED_ELEMENT types, registered by qt_add_qml_module). Builds a namespace
// WITHOUT touching the engine global object, and wires the auto-quit tracker so
// an open RTT session keeps the host loop alive.
//
// extern "C" + default visibility so the require loader can resolve it by name
// (see lib/qore-runtime/native-bindings.cpp).
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsRttSession::setTracker(tracker);

    QJSValue ns = engine->newObject();

    // newQMetaObject() surfaces the class's own Q_ENUMs — RttSession.Tcp,
    // .SWD, … (quirk #1; contrast newQObject(), which does not, quirk #21).
    ns.setProperty(QStringLiteral("RttSession"),
                   engine->newQMetaObject(&JsRttSession::staticMetaObject));

    return ns;
}
