#include "http-connection.h"

#include <QHostAddress>
#include <QHttpServerRequest>
#include <QSslSocket>
#include <QTimer>
#include <QWebSocket>

// Request line, headers and chunk framing come on top of the body.
static qint64 rawLimit(qint64 maximumBodySize)
{
    return maximumBodySize + maximumBodySize / 8 + 256 * 1024;
}

// How long a refused client may go on sending before it is cut off. Closing at
// once would reset the connection, and the client would never read why.
static constexpr int kRefusedLingerMs = 2000;

// -----------------------------------------------------------------------------

static QString joinKey(const QHostAddress& remote, quint16 remotePort,
                       const QHostAddress& local, quint16 localPort)
{
    return QStringLiteral("%1|%2|%3|%4").arg(remote.toString()).arg(remotePort)
                                        .arg(local.toString()).arg(localPort);
}

QString HttpConnection::keyOf(const QHttpServerRequest& r)
{
    return joinKey(r.remoteAddress(), r.remotePort(), r.localAddress(), r.localPort());
}

QString HttpConnection::keyOf(const QWebSocket& s)
{
    return joinKey(s.peerAddress(), s.peerPort(), s.localAddress(), s.localPort());
}

qint64 encryptedBacklog(const QAbstractSocket* socket)
{
    const auto* tls = qobject_cast<const QSslSocket*>(socket);
    return tls ? tls->encryptedBytesToWrite() : 0;
}

// -----------------------------------------------------------------------------

HttpConnection::HttpConnection(QTcpSocket* socket, const qint64& maximumBodySize,
                               QObject* parent)
    : QObject(parent), m_socket(socket), m_maximumBodySize(maximumBodySize),
      m_key(joinKey(socket->peerAddress(), socket->peerPort(),
                    socket->localAddress(), socket->localPort()))
{
    connect(socket, &QIODevice::readyRead, this, &HttpConnection::beforeQt);
    if (auto* tls = qobject_cast<QSslSocket*>(socket))
        connect(tls, &QSslSocket::encryptedBytesWritten, this, &HttpConnection::bytesWritten);
    else
        connect(socket, &QIODevice::bytesWritten, this, &HttpConnection::bytesWritten);
    connect(socket, &QAbstractSocket::disconnected, this, &HttpConnection::closed,
            Qt::QueuedConnection);
}

void HttpConnection::connectLast()
{
    if (m_socket)
        connect(m_socket, &QIODevice::readyRead, this, &HttpConnection::afterQt);
}

// -----------------------------------------------------------------------------

void HttpConnection::beforeQt()
{
    if (m_webSocket || !m_socket)
        return;
    if (m_refused) {
        m_socket->readAll();
        return;
    }
    m_waiting = m_socket->bytesAvailable();
    if (m_maximumBodySize >= 0 && m_taken + m_waiting > rawLimit(m_maximumBodySize))
        refuse();
}

// Qt keeps an unfinished body partly on the socket (up to a Content-Length) and
// partly to itself (chunks), so what it took has to be added up.
void HttpConnection::afterQt()
{
    if (m_webSocket || m_refused || !m_socket)
        return;
    const qint64 left = m_socket->bytesAvailable();
    m_taken += qMax<qint64>(0, m_waiting - left);
    m_waiting = left;
}

void HttpConnection::refuse()
{
    m_refused = true;
    qWarning("HttpServer: a request from %s is larger than %lld bytes, refused",
             qPrintable(m_socket->peerAddress().toString()), qlonglong(m_maximumBodySize));
    if (m_answering) {          // an answer is on its way: nothing can be said now
        m_socket->abort();
        return;
    }
    // Qt reads in a transaction, which keeps all it has read: that has to end, and
    // Qt (its handler is the socket's parent) must not start another.
    disconnect(m_socket, &QIODevice::readyRead, m_socket->parent(), nullptr);
    if (m_socket->isTransactionStarted())
        m_socket->commitTransaction();
    m_socket->readAll();
    m_socket->write("HTTP/1.1 413 Request Entity Too Large\r\n"
                    "Connection: close\r\nContent-Length: 0\r\n\r\n");
    QTimer::singleShot(kRefusedLingerMs, m_socket, [s = m_socket.data()] { s->abort(); });
}

// -----------------------------------------------------------------------------

void HttpConnection::requestArrived()
{
    m_answering = true;
    m_taken = 0;
    m_waiting = m_socket ? m_socket->bytesAvailable() : 0;
}

void HttpConnection::answered()        { m_answering = false; }
void HttpConnection::becameWebSocket() { m_webSocket = true; }

qint64 HttpConnection::encryptedBytesToWrite() const { return encryptedBacklog(m_socket); }

qint64 HttpConnection::bytesToWrite() const
{
    return m_socket ? m_socket->bytesToWrite() + encryptedBytesToWrite() : 0;
}

void HttpConnection::hangUp()
{
    if (m_socket)
        m_socket->disconnectFromHost();
}
