#pragma once

#include <QObject>
#include <QJSValue>
#include <QPointer>
#include <QtQmlIntegration>
#include "gc-pin.h"
#include "web-socket-util.h"

class EventTracker;
class QNetworkRequest;
class QWebSocket;
class WebSocketDevice;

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

    Q_INVOKABLE explicit JsWebSocketClient(QObject* parent = nullptr);
    ~JsWebSocketClient() override;

    // Opens a connection to a ws:// or wss:// URL. Retains the tracker until the
    // connection closes or errors. One still open is aborted first, with `closed`.
    Q_INVOKABLE void open(const QString& url);

    // Same, with handshake/TLS options — the door a remote peer needs:
    //   { headers: { Name: value },  // raw handshake headers (Authorization, Cookie)
    //     insecure: bool,            // accept ANY peer certificate (self-signed device)
    //     caFile: string }           // PEM bundle that REPLACES the system trust
    //                                // anchors (pinning); an unreadable file
    //                                // leaves the trust set empty, not the
    //                                // system default — fail closed.
    // Credentials go in a header, never the URL (a URL lands in logs). Distinct
    // arity from the 1-arg form, so V4 dispatches correctly (quirk #11).
    Q_INVOKABLE void open(const QString& url, const QVariantMap& options);

    // Sends binary for an ArrayBuffer or typed array, else text. Returns the bytes
    // sent or queued; 0, with a warning, while there is no connection: wait for
    // `connected`.
    Q_INVOKABLE qint64 send(const QJSValue& msg);

    // Bytes the server has not taken yet (see the accepted socket's).
    Q_INVOKABLE qint64 bytesToWrite() const;

    // A larger message ends the connection with 1009; default 32 MiB, -1 = no limit.
    Q_INVOKABLE void   setMaxAllowedIncomingMessageSize(qint64 bytes);
    Q_INVOKABLE qint64 maxAllowedIncomingMessageSize() const;

    // Sends a ping; the reply arrives as the `pong` signal (round-trip ms).
    Q_INVOKABLE void ping(const QJSValue& payload = QJSValue());

    // Closes with an optional close code (default 1000 normal) + reason, behind
    // what is still unsent. abort() drops that and closes at once.
    Q_INVOKABLE void close(int code = 1000, const QString& reason = QString());
    Q_INVOKABLE void abort();
    Q_INVOKABLE QString url() const;

    // Byte-stream door onto this socket (BINARY messages only) for a consumer
    // that wants a QIODevice — a Tui `Screen`'s `ttyDevice`. Text messages stay
    // on `message` as the control channel. See web-socket-device.h.
    Q_INVOKABLE QObject* device();

signals:
    void connected();
    void message(const QString& text);
    void binaryMessage(const QByteArray& data);
    void pong(double elapsedMs);
    void bytesWritten(double bytes);
    void closed(int code, const QString& reason);
    void error(const QString& reason);
    // TLS handshake complaints, as human-readable strings. Emitted even when
    // `insecure` made us proceed anyway — so a script can report what it accepted.
    void sslErrors(const QStringList& errors);

private:
    void start(const QNetworkRequest& request);
    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;

    QWebSocket* m_sock;
    ClosingCause m_cause;
    QPointer<WebSocketDevice> m_device;   // lazily created; may be reparented away
    bool m_retained = false;
    bool m_warned = false;      // of a send() without a connection, once per open()
    bool m_insecure = false;    // last open()'s waiver; read by the ctor's sslErrors handler
    GcPin m_gcPin;              // not collectable while retained (see gc-pin.h)
};
