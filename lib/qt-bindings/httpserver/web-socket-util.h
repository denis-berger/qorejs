#pragma once

#include <QObject>
#include <QTimer>
#include <QWebSocket>

#include <functional>
#include <utility>

// Largest message a socket takes unless told otherwise. Qt's own default is 2 GiB,
// and a message is held in memory until it is complete.
inline constexpr qint64 kDefaultMaxMessage = 32 * 1024 * 1024;

inline void limitMessages(QWebSocket* socket, qint64 bytes)
{
    const quint64 max = bytes < 0 ? QWebSocket::maxIncomingMessageSize() : quint64(bytes);
    socket->setMaxAllowedIncomingMessageSize(max);
    socket->setMaxAllowedIncomingFrameSize(qMin(max, QWebSocket::maxIncomingFrameSize()));
}

// Why a socket was closed. A message over the limit ends it with 1009, but QWebSocket::close()
// writes before it notes that it closes, and over TLS that can read the next fragments at
// once. Qt has dropped the message by then, so they continue nothing: that second error (1002)
// takes the place of the first in closeCode(), and only the peer gets the right one. We know
// better, a message had begun.
class ClosingCause
{
public:
    void watch(QWebSocket* socket, QObject* owner)
    {
        QObject::connect(socket, &QWebSocket::connected, owner, [this] { m_begun = false; });
        QObject::connect(socket, &QWebSocket::textFrameReceived, owner,
                         [this](const QString&, bool last) { m_begun = !last; });
        QObject::connect(socket, &QWebSocket::binaryFrameReceived, owner,
                         [this](const QByteArray&, bool last) { m_begun = !last; });
    }
    int code(const QWebSocket* socket) const
    {
        return isTooBig(socket) ? QWebSocketProtocol::CloseCodeTooMuchData : socket->closeCode();
    }
    QString reason(const QWebSocket* socket) const
    {
        return isTooBig(socket) ? QStringLiteral("Received message is too big.") : socket->closeReason();
    }

private:
    bool isTooBig(const QWebSocket* socket) const
    {
        return m_begun && socket->closeCode() == QWebSocketProtocol::CloseCodeProtocolError
            && socket->closeReason().contains(QLatin1String("nothing to continue"));
    }

    bool m_begun = false;
};

// After close(): the closing frame waits behind everything unsent, so a peer that
// reads nothing would hold the connection for good. Cut it when nothing has moved
// for five seconds.
inline void abortWhenStalled(QWebSocket* socket, std::function<qint64()> backlog)
{
    if (socket->state() == QAbstractSocket::UnconnectedState)
        return;
    const qint64 before = backlog();
    auto* timer = new QTimer(socket);
    QObject::connect(timer, &QTimer::timeout, socket,
        [socket, timer, backlog = std::move(backlog), last = before]() mutable {
            const qint64 now = backlog();
            if (socket->state() == QAbstractSocket::UnconnectedState || now >= last) {
                timer->deleteLater();
                socket->abort();
            }
            last = now;
        });
    timer->start(5000);
}
