#pragma once

#include <QByteArray>
#include <QIODevice>
#include <QPointer>

#include <functional>

#include "js-args.h"

class QWebSocket;

// The binary messages of a WebSocket as a byte stream, for a consumer that wants a QIODevice: the
// `ttyDevice` of a Tui `Screen`. Message boundaries are lost on purpose. Text messages do not come
// here, they are the host's control channel and stay on the wrapper's `message`.
//
// It lives here because lib/tui must not need QtNetwork. What StreamTty asks of it:
//  - StreamTty takes ownership with setParent(), so it can leave its socket wrapper.
//  - The wrapper of an accepted socket goes with the connection, so it can outlive the QWebSocket.
//  - The end of the peer has to come as readChannelFinished(), StreamTty makes closed() of it.
class WebSocketDevice : public QIODevice {
    Q_OBJECT

public:
    // What the owner of the socket does for this view of it: send one binary
    // message (the bytes taken, 0 for none), and tell how much is still unsent,
    // which QWebSocket::bytesToWrite() does not know over TLS.
    struct Link {
        std::function<qint64(const QByteArray&)> send;
        std::function<qint64()>                  backlog;
    };
    WebSocketDevice(QWebSocket* sock, Link link, QObject* parent = nullptr);

    bool   isSequential() const override { return true; }
    qint64 bytesAvailable() const override;

    // For scripts, which see no plain public methods of a returned QObject (quirk #16).
    Q_INVOKABLE QByteArray readAllBytes()                 { return toScript(QIODevice::readAll()); }
    Q_INVOKABLE qint64     writeBytes(const QJSValue& d) { return writeArg(*this, d); }
    Q_INVOKABLE qint64     available() const              { return bytesAvailable(); }
    Q_INVOKABLE qint64     bytesToWrite() const override;
    bool   waitForBytesWritten(int msecs) override;
    void   close() override;

protected:
    qint64 readData(char* data, qint64 maxlen) override;
    qint64 writeData(const char* data, qint64 len) override;

private:
    void peerGone();

    // The most that waits to be read. Keystrokes come nowhere near it: a peer that gets there is
    // flooding a consumer that does not read, and is cut off before it spends the host's memory.
    static constexpr qint64 kMaxBuffered = 4 * 1024 * 1024;

    QPointer<QWebSocket> m_sock;    // may die before this device
    Link                 m_link;
    QByteArray           m_rx;      // inbound binary payloads, concatenated (<= kMaxBuffered)
    bool                 m_gone = false;
};
