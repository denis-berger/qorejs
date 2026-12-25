#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVariantMap>

// RttBackend — the transport seam behind JsRttSession (plans/done/022-rtt-terminal.md §D1).
//
// A plain QObject with no QML macro: this type never crosses into JS or QML.
// Callers name a transport once, in JsRttSession::open()'s option map; every
// other part of the session, and the whole UI above it, is transport-agnostic.
//
// The split is NOT cosmetic. The native J-Link backend must poll — RTT has no
// readiness signal, RTTERMINAL_Read simply returns bytes-available-now — while
// the TCP backend must NOT, because QTcpSocket::readyRead is free. An `if`
// inside the session would put a timer in the wrong object. Hence: this base
// declares no timer, no interval member and no tick, and JLinkBackend is the
// only subclass that owns a QTimer.
class RttBackend : public QObject {
    Q_OBJECT

public:
    explicit RttBackend(QObject* parent = nullptr) : QObject(parent) {}
    ~RttBackend() override = default;

    // Establish the link. `opts` is the session's already-validated option map.
    // Returns false and fills *err on failure; must never throw, and must never
    // emit fatal() from inside this call — a failed open is a return value, not
    // an event.
    virtual bool open(const QVariantMap& opts, QString* err) = 0;

    // Idempotent and best-effort. Must NOT emit fatal() or warning(): a
    // deliberate close is not a failure.
    virtual void close() = 0;

    virtual bool isOpen() const = 0;

    // Every channel the session vends, called both before and after open() —
    // the session lets callers bind channels before connecting.
    virtual void registerChannel(int up, int down) = 0;

    // Bytes to the device's down channel. All of them are taken (and may wait for the
    // target), or none: returns the count, or -1 when the channel is not writable or
    // the link is not open.
    virtual qint64 write(int down, const QByteArray& data) = 0;

    // One line for a status bar, e.g. "/opt/SEGGER/.../libjlinkarm.so (V9.24a)"
    // or "127.0.0.1 ch0:9090 ch1:9091".
    virtual QString describe() const = 0;

    // No-op in the base. JLinkBackend is the ONLY override — see the class
    // comment. Virtual (rather than a qobject_cast at the call site) so the
    // session can forward pollInterval changes without knowing the subclass.
    virtual void setPollInterval(int ms) { Q_UNUSED(ms) }

signals:
    // Raw bytes as read, on the owning thread. The session routes these to the
    // matching channel, which owns the UTF-8 reassembly.
    void dataRead(int up, const QByteArray& raw);

    // Transient — the link is still up (e.g. a USB hiccup, a write to a channel
    // with no down buffer).
    void warning(const QString& message);

    // The link is down and the backend has already stopped itself. Emitted at
    // most once per open().
    void fatal(const QString& message);
};
