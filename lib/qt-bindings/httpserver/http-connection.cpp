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
                               const int& keepAlive, QObject* parent)
    : QObject(parent), m_socket(socket), m_maximumBodySize(maximumBodySize),
      m_keepAlive(keepAlive),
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

    m_quiet.setSingleShot(true);
    connect(&m_quiet, &QTimer::timeout, this, &HttpConnection::waitedTooLong);
    connect(this, &HttpConnection::bytesWritten, this, &HttpConnection::madeProgress);
    startWaiting();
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
    madeProgress(m_socket->bytesAvailable() - m_waiting);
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
    m_quiet.stop();
    m_taken = 0;
    m_waiting = m_socket ? m_socket->bytesAvailable() : 0;
}

void HttpConnection::answered()
{
    m_answering = false;
    if (!m_webSocket)
        startWaiting();
}

void HttpConnection::sendingFile() { startWaiting(); }

void HttpConnection::becameWebSocket()
{
    m_webSocket = true;
    m_quiet.stop();
}

// Qt writes a status line and nothing else, neither a length nor an end. A browser
// takes that for a refusal; a proxy waits for the rest and tells its client nothing.
void HttpConnection::refusedUpgrade()
{
    answered();
    QTimer::singleShot(0, this, &HttpConnection::hangUp);
}

// -----------------------------------------------------------------------------

// Without a limit it runs as well: makeRoom() goes by what is left of it.
static int wholePatience(int keepAlive) { return keepAlive > 0 ? keepAlive : 60 * 1000; }

void HttpConnection::startWaiting() { m_quiet.start(wholePatience(m_keepAlive)); }

// Every byte buys a millisecond, up to the whole time: a client that is slow but steady
// stays, one that only sends a byte now and then to keep its place does not.
void HttpConnection::madeProgress(qint64 bytes)
{
    if (m_quiet.isActive() && bytes > 0)
        m_quiet.start(int(qMin<qint64>(m_quiet.remainingTime() + bytes,
                                       wholePatience(m_keepAlive))));
}

void HttpConnection::waitedTooLong()
{
    if (m_keepAlive <= 0)
        return;
    if (bytesToWrite() > 0)     // it does not read its answer
        drop();
    else
        hangUp();
}

bool HttpConnection::isIdle() const
{
    return !m_answering && !m_webSocket && m_socket
        && m_socket->state() == QAbstractSocket::ConnectedState && bytesToWrite() == 0;
}

void HttpConnection::drop()
{
    if (m_socket)
        m_socket->abort();
}

// -----------------------------------------------------------------------------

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
