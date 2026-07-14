#include "js-http-server.h"
#include "js-web-socket.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// JS door for `require('qore:httpserver')` (the QML door is the declarative
// QML_NAMED_ELEMENT(HttpServer) type, registered by qt_add_qml_module). Builds
// a namespace of Q-prefixed constructors WITHOUT touching the engine global
// object, and wires the auto-quit tracker so a listening server keeps the host
// loop alive.
//
// extern "C" + default visibility so the require loader can resolve it by name
// (see lib/qore-runtime/native-bindings.cpp).
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsHttpServer::setTracker(tracker);
    JsHttpServer::setEngine(engine);
    JsWebSocketClient::setTracker(tracker);
    JsWebSocketClient::setEngine(engine);

    QJSValue ns = engine->newObject();
    ns.setProperty(QStringLiteral("HttpServer"),
                   engine->newQMetaObject(&JsHttpServer::staticMetaObject));
    ns.setProperty(QStringLiteral("WebSocket"),
                   engine->newQMetaObject(&JsWebSocketClient::staticMetaObject));
    return ns;
}
