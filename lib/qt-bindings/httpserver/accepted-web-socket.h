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

// An accepted QWebSocket, the argument of a ws() handler. It owns the socket. Once it is closed it
// belongs to the script: what is still called then does nothing.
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

    // The answer is the signal `pong`, with the round trip in ms.
    Q_INVOKABLE void ping(const QJSValue& payload = QJSValue());

    // Goes out behind what is still unsent. abort() drops that and closes at once.
    Q_INVOKABLE void close(int code = 1000, const QString& reason = QString());
    Q_INVOKABLE void abort() { if (m_socket) m_socket->abort(); }

    // The binary messages as a byte stream, see web-socket-device.h. Made once, and it may outlive
    // this wrapper. Text stays on `message`.
    Q_INVOKABLE QObject* device();

    Q_INVOKABLE QString path() const { return requestUrl().path(); }
    Q_INVOKABLE QString url() const { return requestUrl().toString(); }
    Q_INVOKABLE QString peerAddress() const
    {
        return m_socket ? m_socket->peerAddress().toString() : QString();
    }

    // The headers of the upgrade request, as the setWebSocketAuth() hook saw them. The hook and the
    // ws() handler share nothing but the socket: a handler that has to know whom the hook let in
    // reads the credential here again.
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
