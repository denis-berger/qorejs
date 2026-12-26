#include "accepted-web-socket.h"
#include "gc-pin.h"
#include "js-args.h"

#include <QHostAddress>
#include <QNetworkRequest>

#include <utility>

JsWebSocket::JsWebSocket(std::unique_ptr<QWebSocket> socket, HttpConnection* connection,
                         qint64 maximumBacklog, QObject* parent)
    : QObject(parent), m_socket(socket.release()), m_connection(connection),
      m_maximumBacklog(maximumBacklog)
{
    m_socket->setParent(this);
    connect(m_socket, &QWebSocket::textMessageReceived, this, &JsWebSocket::message);
    connect(m_socket, &QWebSocket::binaryMessageReceived, this,
            [this](const QByteArray& data) { emit binaryMessage(toScript(data)); });
    connect(m_socket, &QWebSocket::pong, this,
            [this](quint64 elapsed, const QByteArray&) { emit pong(double(elapsed)); });
    m_cause.watch(m_socket, this);
    if (m_connection)
        connect(m_connection, &HttpConnection::bytesWritten, this,
                [this](qint64 n) { emit bytesWritten(double(n)); });
    connect(m_socket, &QWebSocket::disconnected, this, [this] {
        if (m_dropped)
            emit closed(QWebSocketProtocol::CloseCodePolicyViolated,
                        QStringLiteral("the peer reads too slowly"));
        else
            emit closed(m_cause.code(m_socket), m_cause.reason(m_socket));
        m_socket->deleteLater();
        handToScript(this);
    });
}

// -----------------------------------------------------------------------------

qint64 JsWebSocket::bytesToWrite() const
{
    return (m_socket ? m_socket->bytesToWrite() : 0)
         + (m_connection ? m_connection->encryptedBytesToWrite() : 0);
}

bool JsWebSocket::hasRoom()
{
    if (m_dropped)
        return false;
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState) {
        if (!std::exchange(m_warned, true))
            qWarning("WebSocket.send: the connection is closed, the message is lost");
        return false;
    }
    if (m_maximumBacklog < 0 || bytesToWrite() <= m_maximumBacklog)
        return true;
    m_dropped = true;
    qWarning("HttpServer: %s does not read, %lld bytes wait for it — dropped",
             qPrintable(peerAddress()), qlonglong(bytesToWrite()));
    // Queued: `closed` makes a host destroy the document this very send came from.
    QMetaObject::invokeMethod(m_socket, [s = m_socket.data()] { s->abort(); }, Qt::QueuedConnection);
    return false;
}

qint64 JsWebSocket::send(const QJSValue& message)
{
    if (!hasRoom())
        return 0;
    if (const auto bytes = bytesOf(message))
        return m_socket->sendBinaryMessage(*bytes);
    return m_socket->sendTextMessage(message.toString());
}

void JsWebSocket::ping(const QJSValue& payload)
{
    if (m_socket)
        m_socket->ping(payload.isString() ? payload.toString().toUtf8() : QByteArray());
}

void JsWebSocket::close(int code, const QString& reason)
{
    if (!m_socket)
        return;
    m_socket->close(QWebSocketProtocol::CloseCode(code), reason);
    abortWhenStalled(m_socket, [this] { return bytesToWrite(); });
}

// -----------------------------------------------------------------------------

QObject* JsWebSocket::device()
{
    if (!m_device) {
        QPointer<JsWebSocket> self(this);
        m_device = new WebSocketDevice(m_socket, {
            [self](const QByteArray& bytes) {
                return self && self->hasRoom() ? self->m_socket->sendBinaryMessage(bytes) : 0;
            },
            [self] { return self ? self->bytesToWrite() : 0; } }, this);
    }
    return m_device;
}

QVariantMap JsWebSocket::requestHeaders() const
{
    QVariantMap out;
    if (!m_socket)
        return out;
    const QNetworkRequest request = m_socket->request();
    for (const QByteArray& name : request.rawHeaderList())
        out.insert(QString::fromLatin1(name), QString::fromLatin1(request.rawHeader(name)));
    return out;
}
