#include <qorelog/network-backend.h>

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// The door of require("qore:lognet"), found by name (lib/qore-runtime/native-bindings.cpp). It has no
// use for the tracker: a log sink only writes when something else logs, and keeps no process.
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* /*tracker*/)
{
    QJSValue ns = engine->newObject();
    ns.setProperty(QStringLiteral("NetworkBackend"),
                   engine->newQMetaObject(&QoreLog::NetworkBackend::staticMetaObject));
    return ns;
}
