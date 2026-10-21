#include <qorelog/network-backend.h>

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// JS door for `require('qore:lognet')` onto QoreLog::Net (the QML door is
// `import Log.Net`, lib/log/qml-net). Builds a namespace with the
// NetworkBackend constructor WITHOUT touching the engine global object. The
// auto-quit tracker is ignored: a log sink is passive (it only writes when
// something else logs) and must not hold the host loop alive on its own.
//
// extern "C" + default visibility so the require loader resolves it by name
// (see lib/qore-runtime/native-bindings.cpp).
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* /*tracker*/)
{
    QJSValue ns = engine->newObject();
    ns.setProperty(QStringLiteral("NetworkBackend"),
                   engine->newQMetaObject(&QoreLog::NetworkBackend::staticMetaObject));
    return ns;
}
