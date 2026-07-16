#include "js-network-backend.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// JS door for `require('qore:lognet')` (the QML door is the declarative
// QML_NAMED_ELEMENT(NetworkBackend) type, registered by qt_add_qml_module).
// Builds a namespace with the NetworkBackend constructor WITHOUT touching the
// engine global object. The auto-quit tracker is ignored: a log sink is passive
// (it only writes when something else logs) and must not hold the host loop
// alive on its own.
//
// extern "C" + default visibility so the require loader resolves it by name
// (see lib/qore-runtime/native-bindings.cpp).
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* /*tracker*/)
{
    QJSValue ns = engine->newObject();
    ns.setProperty(QStringLiteral("NetworkBackend"),
                   engine->newQMetaObject(&NetworkBackend::staticMetaObject));
    return ns;
}
