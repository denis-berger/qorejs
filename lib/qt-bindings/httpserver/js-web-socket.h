#pragma once

#include <QObject>
#include <QJSValue>
#include <QtQmlIntegration>

class EventTracker;
class QQmlEngine;
class QWebSocket;

// JS-facing client WebSocket. The server side (accepted sockets handed to a
// ws() handler) uses an internal wrapper in js-http-server.cpp; this is the
// *outbound* half — a client that connects to a ws:// URL. Shipped in the same
// Qore.HttpServer plugin (it already links Qt6::WebSockets), so a script can
// both serve and connect. One `.so`, two doors:
//   - JS:   `const H = require('qore:httpserver'); const c = new H.WebSocket()`
//   - QML:  `import Qore.HttpServer` -> `WebSocket { ... }`
//
// Composition over a QWebSocket member (like the server wrapper) so JS connects
// to this object's OWN signals — inherited-signal surfacing through
// newQMetaObject is unverified, own signals are certain. Retains the auto-quit
// tracker while a connection is live.
class JsWebSocketClient : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(WebSocket)

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }
    static void setEngine(QQmlEngine* e)    { s_engine = e; }

    Q_INVOKABLE explicit JsWebSocketClient(QObject* parent = nullptr);
    ~JsWebSocketClient() override;

    // Opens a connection to a ws:// or wss:// URL. Retains the tracker until the
    // connection closes or errors.
    Q_INVOKABLE void open(const QString& url);

    // Sends text for a string, binary for an ArrayBuffer/QByteArray.
    Q_INVOKABLE void send(const QJSValue& msg);

    Q_INVOKABLE void close();
    Q_INVOKABLE QString url() const;

signals:
    void connected();
    void message(const QString& text);
    void binaryMessage(const QByteArray& data);
    void closed();
    void error(const QString& reason);

private:
    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;
    static thread_local QQmlEngine*   s_engine;

    QWebSocket* m_sock;
    bool m_retained = false;
};
