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
