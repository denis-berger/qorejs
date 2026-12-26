#pragma once

#include <QByteArray>
#include <QIODevice>
#include <QPointer>

#include <functional>

#include "js-args.h"

class QWebSocket;

// WebSocketDevice — a QIODevice facade over a QWebSocket's BINARY channel, so a
// consumer that wants a byte stream (a Tui `Screen`'s `ttyDevice`, i.e.
// StreamTty) can sit on a WebSocket. Lives in the Qore.HttpServer plugin, NOT in
// lib/tui: Tui is QtNetwork-free by design and the transport is a host concern
// (plans/011-tui-terminal-abstraction.md §7.4).
//
// Message boundaries are deliberately NOT preserved on read — inbound binary
// payloads concatenate into one stream, which is exactly what StreamTty's
// length-prefixed parser wants (it accumulates across arbitrary segmentation).
// TEXT messages are NOT delivered here: they are the host's control channel
// (log records, filters) and stay on the socket wrapper's `message` signal. One
// socket, two channels, no extra framing.
//
// Lifetime — three rules, each learned from the raw-TCP path it replaces:
//  1. StreamTty's ctor does `device->setParent(this)`: it TAKES OWNERSHIP. The
//     device is created parented to its socket wrapper (CppOwnership, no V4 GC
//     hazard — see gc-pin.h) and must tolerate being reparented away.
//  2. The server-side wrapper self-destructs on disconnect, so the device can
//     outlive the QWebSocket: hence QPointer + a `destroyed` connection.
//  3. Peer-gone must surface as readChannelFinished() — that is the signal
//     StreamTty turns into closed(), which the serve host's teardown relies on.
class WebSocketDevice : public QIODevice {
    Q_OBJECT

public:
    // What the owner of the socket does for this view of it: send one binary
    // message (the bytes taken, 0 for none), and tell how much is still unsent —
    // which QWebSocket::bytesToWrite() does not know over TLS.
    struct Link {
        std::function<qint64(const QByteArray&)> send;
        std::function<qint64()>                  backlog;
    };
    WebSocketDevice(QWebSocket* sock, Link link, QObject* parent = nullptr);

    bool   isSequential() const override { return true; }
    qint64 bytesAvailable() const override;

    // Script-facing re-exposure (quirk #16: plain public methods on a QObject*
    // returned to JS are invisible — only slots/Q_INVOKABLE/properties are). The
    // C++ consumer (StreamTty) uses the QIODevice API directly; these exist so a
    // script can drive or observe the same stream.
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

    // Ceiling on undrained inbound bytes. This channel carries keystrokes one way
    // and rendered frames the other, so anything near it is a peer flooding a
    // consumer that is not reading — closed rather than buffered, so an
    // unauthenticated peer cannot spend the host's memory.
    static constexpr qint64 kMaxBuffered = 4 * 1024 * 1024;

    QPointer<QWebSocket> m_sock;    // may die before this device
    Link                 m_link;
    QByteArray           m_rx;      // inbound binary payloads, concatenated (<= kMaxBuffered)
    bool                 m_gone = false;
};
