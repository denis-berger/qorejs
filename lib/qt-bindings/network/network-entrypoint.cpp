#include "js-host-info.h"
#include "js-network-access-manager.h"
#include "js-network-interface.h"
#include "js-network-reply.h"
#include "js-network-request.h"
#include "js-tcp-server.h"
#include "js-tcp-socket.h"
#include "js-udp-socket.h"
#include "js-ssl-socket.h"
#include "register-util.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// The door of require("qore:network"), found by name (lib/qore-runtime/native-bindings.cpp).
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsTcpServer::setTracker(tracker);
    JsTcpSocket::setTracker(tracker);
    JsSslSocket::setTracker(tracker);
    JsUdpSocket::setTracker(tracker);
    JsNetworkAccessManager::setTracker(tracker);
    JsHostInfo::setTracker(tracker);

    QJSValue ns = engine->newObject();

    ns.setProperty(QStringLiteral("QTcpServer"),
                   engine->newQMetaObject(&JsTcpServer::staticMetaObject));
    ns.setProperty(QStringLiteral("QTcpSocket"),
                   engine->newQMetaObject(&JsTcpSocket::staticMetaObject));
    ns.setProperty(QStringLiteral("QSslSocket"),
                   engine->newQMetaObject(&JsSslSocket::staticMetaObject));
    ns.setProperty(QStringLiteral("QUdpSocket"),
                   engine->newQMetaObject(&JsUdpSocket::staticMetaObject));
    ns.setProperty(QStringLiteral("QNetworkRequest"),
                   engine->newQMetaObject(&JsNetworkRequest::staticMetaObject));
    ns.setProperty(QStringLiteral("QNetworkReply"),
                   engine->newQMetaObject(&JsNetworkReply::staticMetaObject));
    ns.setProperty(QStringLiteral("QNetworkAccessManager"),
                   engine->newQMetaObject(&JsNetworkAccessManager::staticMetaObject));

    auto* netIface = new JsNetworkInterface(engine);
    QQmlEngine::setObjectOwnership(netIface, QQmlEngine::CppOwnership);
    ns.setProperty(QStringLiteral("QNetworkInterface"), engine->newQObject(netIface));

    // V4 calls no static functions of a class, so QHostInfo is a plain object: its functions make
    // Promises around those of this one, which the script does not see.
    auto* hostInfo = new JsHostInfo(engine);
    QQmlEngine::setObjectOwnership(hostInfo, QQmlEngine::CppOwnership);
    QJSValue hostFactory = engine->evaluate(QStringLiteral(R"JS(
        (function(h){
            return {
                lookup: function(name) {
                    return new Promise(function(res, rej) { h.lookup(name, res, rej); });
                },
                reverse: function(addr) {
                    return new Promise(function(res, rej) { h.reverse(addr, res, rej); });
                },
                localHostName: function() { return h.localHostName(); },
                localDomainName: function() { return h.localDomainName(); }
            };
        })
    )JS"));
    ns.setProperty(QStringLiteral("QHostInfo"),
                   hostFactory.call({ engine->newQObject(hostInfo) }));

    return ns;
}
