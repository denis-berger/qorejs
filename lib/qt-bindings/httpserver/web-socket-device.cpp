#include "web-socket-device.h"

#include <QWebSocket>

#include <cstring>

WebSocketDevice::WebSocketDevice(QWebSocket* sock, Link link, QObject* parent)
    : QIODevice(parent), m_sock(sock), m_link(std::move(link))
{
    setOpenMode(QIODevice::ReadWrite);

    if (!m_sock)
        return;

    connect(m_sock, &QWebSocket::binaryMessageReceived, this,
            [this](const QByteArray& payload) {
                if (payload.isEmpty())
                    return;
                m_rx += payload;
                // Bound the buffer: nothing legitimate on this channel (keys and
                // resizes upstream, a rendered frame downstream) approaches the
                // cap, so reaching it means a peer is pushing at a consumer that
                // isn't draining. Drop the connection rather than grow without
                // limit — an unauthenticated peer must not be able to spend the
                // host's memory.
                if (m_rx.size() > kMaxBuffered) {
                    qWarning("WebSocketDevice: peer exceeded the %lld-byte read "
                             "buffer — closing", qint64(kMaxBuffered));
                    m_rx.clear();
                    m_sock->close(QWebSocketProtocol::CloseCodeTooMuchData,
                                  QStringLiteral("read buffer overflow"));
                    peerGone();
                    return;
                }
                emit readyRead();
            });
    // Both paths mean the same thing to a byte-stream consumer: no more bytes
    // will ever arrive. StreamTty turns readChannelFinished into closed().
    connect(m_sock, &QWebSocket::disconnected, this, [this] { peerGone(); });
    connect(m_sock, &QObject::destroyed, this, [this] { peerGone(); });
}

void WebSocketDevice::peerGone()
{
    if (m_gone)
        return;
    m_gone = true;
    emit readChannelFinished();
}

qint64 WebSocketDevice::bytesAvailable() const
{
    return m_rx.size() + QIODevice::bytesAvailable();
}

qint64 WebSocketDevice::readData(char* data, qint64 maxlen)
{
    if (maxlen <= 0 || m_rx.isEmpty())
        return 0;
    const qint64 n = qMin<qint64>(maxlen, m_rx.size());
    ::memcpy(data, m_rx.constData(), size_t(n));
    m_rx.remove(0, qsizetype(n));
    return n;
}

qint64 WebSocketDevice::writeData(const char* data, qint64 len)
{
    if (!m_sock || m_gone)
        return -1;
    if (len == 0)
        return 0;
    // One write -> one binary message. The peer concatenates, so the split is
    // invisible to the framing layer above. Report what actually went out: a
    // short count is a partial write the caller must finish, and claiming `len`
    // for it would silently drop the tail of a frame.
    const qint64 sent = m_link.send(QByteArray(data, qsizetype(len)));
    return sent > 0 ? sent : -1;
}

qint64 WebSocketDevice::bytesToWrite() const
{
    return m_sock && !m_gone ? m_link.backlog() : 0;
}

// The restore-sequence flush at teardown (StreamTty::stop) blocks on this so the
// bytes actually leave before the loop unwinds.
bool WebSocketDevice::waitForBytesWritten(int msecs)
{
    if (!m_sock || m_gone)
        return false;
    m_sock->flush();
    Q_UNUSED(msecs);
    return true;
}

void WebSocketDevice::close()
{
    m_rx.clear();
    QIODevice::close();
}
