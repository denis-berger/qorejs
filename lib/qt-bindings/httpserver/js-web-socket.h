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

// The WebSocket client; an accepted socket is a JsWebSocket. It holds a QWebSocket instead of
// being one, so that all signals a script connects to are its own. A live connection keeps the
// process.
class JsWebSocketClient : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(WebSocket)

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE explicit JsWebSocketClient(QObject* parent = nullptr);
    ~JsWebSocketClient() override;

    // ws:// or wss://. A connection that is still open is aborted first, with `closed`.
    Q_INVOKABLE void open(const QString& url);

    // The same with { headers: { Name: value }, insecure: bool, caFile: string }. Credentials go
    // into a header, never into the URL, which lands in logs. `insecure` accepts any certificate.
    // `caFile`, a PEM bundle, replaces the system's trust anchors; if it cannot be read, nothing is
    // trusted.
    Q_INVOKABLE void open(const QString& url, const QVariantMap& options);

    // Sends binary for an ArrayBuffer or typed array, else text. Returns the bytes
    // sent or queued; 0, with a warning, while there is no connection: wait for
    // `connected`.
    Q_INVOKABLE qint64 send(const QJSValue& msg);

    // Bytes the server has not taken yet.
    Q_INVOKABLE qint64 bytesToWrite() const;

    // A larger message ends the connection with 1009; default 32 MiB, -1 = no limit.
    Q_INVOKABLE void   setMaxAllowedIncomingMessageSize(qint64 bytes);
    Q_INVOKABLE qint64 maxAllowedIncomingMessageSize() const;

    // The answer is the signal `pong`, with the round trip in ms.
    Q_INVOKABLE void ping(const QJSValue& payload = QJSValue());

    // Goes out behind what is still unsent. abort() drops that and closes at once.
    Q_INVOKABLE void close(int code = 1000, const QString& reason = QString());
    Q_INVOKABLE void abort();
    Q_INVOKABLE QString url() const;

    // The binary messages as a byte stream, see web-socket-device.h. Text stays on `message`.
    Q_INVOKABLE QObject* device();

signals:
    void connected();
    void message(const QString& text);
    void binaryMessage(const QByteArray& data);
    void pong(double elapsedMs);
    void bytesWritten(double bytes);
    void closed(int code, const QString& reason);
    void error(const QString& reason);
    // What the TLS handshake complained about, also when `insecure` let it pass.
    void sslErrors(const QStringList& errors);

private:
    void start(const QNetworkRequest& request);
    void retainTracker()  { m_alive.begin(this, s_tracker); }
    void releaseTracker() { m_alive.end(this, s_tracker); }

    static thread_local EventTracker* s_tracker;

    QWebSocket* m_sock;
    ClosingCause m_cause;
    QPointer<WebSocketDevice> m_device;   // lazily created; may be reparented away
    bool m_warned = false;      // of a send() without a connection, once per open()
    bool m_insecure = false;    // last open()'s waiver; read by the ctor's sslErrors handler
    KeepAlive m_alive;          // while it is connected or connecting
};
