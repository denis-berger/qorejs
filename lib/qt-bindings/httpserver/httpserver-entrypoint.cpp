#include "js-http-server.h"
#include "js-web-socket.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// The door of require("qore:httpserver"), found by name (lib/qore-runtime/native-bindings.cpp).
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsHttpServer::setTracker(tracker);
    JsWebSocketClient::setTracker(tracker);

    QJSValue ns = engine->newObject();
    ns.setProperty(QStringLiteral("HttpServer"),
                   engine->newQMetaObject(&JsHttpServer::staticMetaObject));
    ns.setProperty(QStringLiteral("WebSocket"),
                   engine->newQMetaObject(&JsWebSocketClient::staticMetaObject));
    return ns;
}
