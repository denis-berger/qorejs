#pragma once

#include "http-connection.h"
#include "web-socket-device.h"
#include "web-socket-util.h"

#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QVariantMap>
#include <QWebSocket>

#include <memory>

// JS-facing wrapper over an accepted QWebSocket, the argument of a ws() handler.
// Owns the socket (parented to this), re-exposes send()/close() as Q_INVOKABLE
// (quirk #16: raw public methods on a returned QObject* are invisible), and
// forwards the socket's signals as message/binaryMessage/closed for JS `.connect`.
// Binary payloads convert QByteArray -> ArrayBuffer via the standard binding rule.
// Once it is closed it belongs to the script: what is still called then does nothing.
class JsWebSocket : public QObject {
    Q_OBJECT
public:
    // `maximumBacklog`: see JsHttpServer::setMaximumBacklog.
    JsWebSocket(std::unique_ptr<QWebSocket> socket, HttpConnection* connection,
                qint64 maximumBacklog, QObject* parent);

    // Sends binary for an ArrayBuffer or typed array, else text. Returns the bytes
    // sent or queued; 0, with a warning, when the connection is gone.
    Q_INVOKABLE qint64 send(const QJSValue& message);

    // Bytes the peer has not taken yet. A producer that ignores it fills the
    // memory at the pace of a slow peer.
    Q_INVOKABLE qint64 bytesToWrite() const;

    // Sends a ping frame; the peer's reply arrives as the `pong` signal (round-
    // trip ms). Optional payload echoed back by the peer.
    Q_INVOKABLE void ping(const QJSValue& payload = QJSValue());

    // Closes with an optional WebSocket close code (default 1000 normal) + reason,
    // behind what is still unsent. abort() drops that and closes at once.
    Q_INVOKABLE void close(int code = 1000, const QString& reason = QString());
    Q_INVOKABLE void abort() { if (m_socket) m_socket->abort(); }

    // The byte-stream door onto this socket, for a consumer that wants a
    // QIODevice — a Tui `Screen`'s `ttyDevice`, i.e. StreamTty. BINARY messages
    // only; text stays on `message` as the control channel. Created once,
    // parented here (CppOwnership); StreamTty reparents it and the device
    // tolerates outliving this wrapper (see web-socket-device.h).
    Q_INVOKABLE QObject* device();

    Q_INVOKABLE QString path() const { return requestUrl().path(); }
    Q_INVOKABLE QString url() const { return requestUrl().toString(); }
    Q_INVOKABLE QString peerAddress() const
    {
        return m_socket ? m_socket->peerAddress().toString() : QString();
    }

    // The upgrade request's headers, as the `setWebSocketAuth` hook saw them
    // ({Name: value}, names as sent). This is what ties the upgrade's verdict to
    // the connection: the hook and the `ws()` handler run at different times with
    // nothing in common but the socket, so a handler that needs to know WHO the
    // hook admitted (a browser's session cookie — plans/020-wui.md §9.9a gap 2) reads
    // the same credential again here. Qt copies the handshake's headers into the
    // accepted socket's request(), so nothing has to be stashed between the two.
    Q_INVOKABLE QVariantMap requestHeaders() const;

signals:
    void message(const QString& text);
    void binaryMessage(const QByteArray& data);
    void pong(double elapsedMs);
    void bytesWritten(double bytes);
    void closed(int code, const QString& reason);

private:
    bool hasRoom();     // false: closed, or the peer reads too slowly and is dropped
    QUrl requestUrl() const { return m_socket ? m_socket->requestUrl() : QUrl(); }

    QPointer<QWebSocket>      m_socket;       // goes when it is closed
    QPointer<HttpConnection>  m_connection;   // the raw socket below
    QPointer<WebSocketDevice> m_device;       // lazily created; may be reparented away
    qint64                    m_maximumBacklog;
    bool                      m_dropped = false;
    bool                      m_warned = false;   // of a send() after the end
    ClosingCause              m_cause;
};
