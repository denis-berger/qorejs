#pragma once

#include "tui/render/ansi-emitter.h"     // ColorTier
#include "tui/terminal/ansi-tty.h"
#include "tui/terminal/restore-sequences.h"

#include <QByteArray>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLatin1StringView>
#include <QPointer>
#include <QSize>

// StreamTty — a TuiAnsiTty backed by any open QIODevice (a connected
// QTcpSocket, QSslSocket, QLocalSocket, pipe, ...). Slice 2 of the terminal
// abstraction (plans/011-tui-terminal-abstraction.md §2.1): the remote/transport
// cut. ANSI rung-1 — present()'s already-emitted ANSI flows straight to
// write(), and the client's framed messages arrive on readyRead.
//
// Wraps QIODevice (QtCore) so the Tui module stays QtNetwork-free: the HOST owns
// the socket (its Qore.Network QTcpSocket) and injects the open device here via
// the Screen's ttyDevice property (Decision §7.4: transport is a host concern).
// No statics, no termios, no signal handlers -> N instances coexist on one event
// loop (the multi-terminal enabler).
//
// §7.1 client handshake. A local TTY answers size()/colorTier() synchronously;
// a socket CANNOT — they arrive after connect. So size()/colorTier() are
// host-set from the CLIENT HANDSHAKE before the first present(). start() does
// NOT imply ready: the Screen gates doRender() on ready() (= "a valid handshake
// arrived"), so no stale 80x24 frame paints first. The first frame renders on
// the first sizeChanged(), which the handshake emits.
//
// Wire protocol — length-prefixed binary frames for ALL client->host messages
// (clean demux of keys vs. control on one byte stream; magic-byte scanning is
// unsafe since keystrokes carry arbitrary 0x80-ff/0x1b bytes):
//
//     +--------+-------------------+--------------------+
//     | type   | len (u32, BE)     | payload[len]       |
//     | 1 byte | 4 bytes big-endian|                    |
//     +--------+-------------------+--------------------+
//
//   0x01 keys       payload = raw keystroke bytes        -> emit dataReceived
//   0x02 resize     payload = JSON {"cols","rows"}       -> setSize + sizeChanged
//   0x03 handshake  payload = JSON {"cols","rows","tier"[,"term"]}
//                   -> setSize + setColorTier + ready=true + write kEnterAlt +
//                      emit sizeChanged (the readiness transition)
//
// Unknown type / len > 1 MiB / truncated trailing frame = protocol violation ->
// drop the stream + emit closed(). No resync: the peer is a trusted qorejs
// client (raw-terminal / NAWS bridging is the separate tui-remote WebSocket
// rung 4/5). setSize() alone does NOT set ready — a client MUST handshake first.
//
// Lifetime: takes ownership of the device (reparented to this). stop() emits the
// registered restore sequence (§5.3) so the client terminal is restored cleanly
// even if the connection stays open; a dropped connection (readChannelFinished)
// surfaces as closed() — the client self-resets.
//
// Header-only (like Headless/Buffer): it adds no signals/slots/properties of its
// own, so it needs no Q_OBJECT/moc — it emits TuiAnsiTty's inherited signals and
// wires the device via connect-lambdas. Do NOT add Q_OBJECT here (would force a
// .cpp and break header-only); the inherited colorTierChanged/sizeChanged signals
// are emitted through the base exactly like dataReceived/closed already are.
class StreamTty : public TuiAnsiTty {
public:
    explicit StreamTty(QIODevice* device, QObject* parent = nullptr)
        : TuiAnsiTty(parent), m_device(device)
    {
        Q_ASSERT(device);
        device->setParent(this);   // take ownership — lifetime tied to the tty
        connect(device, &QIODevice::readyRead, this, [this] {
            if (!m_device)
                return;
            m_rx += m_device->readAll();
            processRx();
        });
        connect(device, &QIODevice::readChannelFinished, this, [this] {
            if (!m_device)
                return;
            // Drain any buffered trailing bytes, then parse whole frames once
            // more (a final complete frame is honored; a trailing partial is
            // dropped — there is no resync point on a length-prefixed stream).
            m_rx += m_device->readAll();
            processRx();
            m_peerGone = true;   // event-driven "peer left" — stop() won't block on a dead socket
            emit closed();
        });
    }

    // Feed bytes that arrived BEFORE this tty was constructed (AutoTty's
    // sniffed first read) through the normal parse path.
    void inject(const QByteArray& rx)
    {
        m_rx += rx;
        processRx();
    }

    // Host-set from a parsed resize frame. Re-emits sizeChanged (drives a
    // re-clamp + re-render). Does NOT set ready — only the handshake does.
    void setSize(QSize s)
    {
        if (m_size == s)
            return;
        m_size = s;
        emit sizeChanged();
    }
    // Emits colorTierChanged on change so TuiTerminal refreshes its cached tier
    // + forces a full re-emit (a tier-only change leaves regionChanged false, so
    // without forceFull the colors would go stale on the next diff).
    void setColorTier(tui::ColorTier t)
    {
        if (m_tier != t) {
            m_tier = t;
            emit colorTierChanged();
        }
    }

    bool write(const QByteArray& ansi) override
    {
        return m_device && m_device->write(ansi) >= 0;
    }
    QSize size() const override { return m_size; }
    tui::ColorTier colorTier() const override { return m_tier; }
    bool isInteractive() const override { return true; }   // runs the input pipeline
    bool ready() const override { return m_handshakeDone; } // §7.1: gated on handshake
    void setRawMode(bool) override {}      // client owns its termios
    void setAltScreen(bool a) override { m_altScreen = a; }  // remembered for the handshake enter
    void start() override {}               // device is already open; enter fires at handshake
    void stop() override
    {
        // Send the registered teardown bytes once (§5.3) so a still-open client
        // is restored; a dropped connection self-resets at the client. Idempotent.
        // stop() runs at aboutToQuit (host hook) with the event loop unwinding,
        // so block until the bytes actually leave the socket — otherwise they
        // sit in the write buffer and die with the process. waitForBytesWritten
        // is a QIODevice virtual (QAbstractSocket overrides it); QtCore-safe.
        // Skip the block when the peer already left (readChannelFinished fired):
        // the restore is undeliverable there, and blocking would log a benign
        // "waitForBytesWritten not allowed in UnconnectedState". No connection-
        // state polling and no QtNetwork dep — just the event we already had.
        if (m_device && !m_restore.isEmpty()) {
            m_device->write(m_restore);
            if (!m_peerGone)
                m_device->waitForBytesWritten(200);
            m_restore.clear();
        }
    }
    void setRestoreSequence(const QByteArray& seq) override { m_restore = seq; }

private:
    // Frame types.
    static constexpr quint8 kTypeKeys       = 0x01;
    static constexpr quint8 kTypeResize     = 0x02;
    static constexpr quint8 kTypeHandshake  = 0x03;
    // Cap on a payload length field — guards against a corrupt length producing
    // an absurd allocation. The real payloads (keystrokes, tiny JSON) are tiny.
    static constexpr quint32 kMaxFramePayload = 1024 * 1024;

    // Peel whole frames off m_rx until the first incomplete one. Called from both
    // readyRead and readChannelFinished. Accumulates across fire-ups, so it is
    // correct under arbitrary TCP segmentation.
    void processRx()
    {
        while (true) {
            if (m_rx.size() < 5)
                return;                          // need the 5-byte header
            const quint8  type = quint8(m_rx[0]);
            const quint32 len  = (quint32(quint8(m_rx[1])) << 24)
                               | (quint32(quint8(m_rx[2])) << 16)
                               | (quint32(quint8(m_rx[3])) << 8)
                               |  quint32(quint8(m_rx[4]));
            if (len > kMaxFramePayload) {        // protocol violation
                m_rx.clear();
                emit closed();
                return;
            }
            if (m_rx.size() < 5 + int(len))
                return;                          // need the full payload
            const QByteArray payload = m_rx.mid(5, int(len));
            m_rx.remove(0, 5 + int(len));
            if (!dispatchFrame(type, payload))   // unknown type -> stream dropped
                return;
        }
    }

    // Returns false if the frame is a protocol violation (caller has already
    // cleared/emitted closed in that case is the caller's job — here we signal).
    bool dispatchFrame(quint8 type, const QByteArray& payload)
    {
        switch (type) {
        case kTypeKeys:
            emit dataReceived(payload);          // raw keystrokes -> KeyParser
            return true;
        case kTypeResize: {
            const auto o = parseJson(payload);
            if (o.contains(QLatin1String("cols")) && o.contains(QLatin1String("rows")))
                setSize(QSize(o.value(QLatin1String("cols")).toInt(qMax(1, m_size.width())),
                              o.value(QLatin1String("rows")).toInt(qMax(1, m_size.height()))));
            return true;
        }
        case kTypeHandshake: {
            const auto o = parseJson(payload);
            const int cols = o.value(QLatin1String("cols")).toInt(m_size.width());
            const int rows = o.value(QLatin1String("rows")).toInt(m_size.height());
            const tui::ColorTier tier = parseTier(o.value(QLatin1String("tier")).toString());
            handleHandshake(QSize(qMax(1, cols), qMax(1, rows)), tier);
            return true;
        }
        default:
            m_rx.clear();
            emit closed();                       // unknown frame type
            return false;
        }
    }

    // The readiness transition. setColorTier first (refreshes TuiTerminal's
    // cached tier + forceFull before the first render), then set m_size DIRECTLY
    // — NOT via the public setSize(), whose same-value short-circuit would
    // swallow the sizeChanged emit for a client that is exactly the 80x24
    // default (wedging the screen blank forever). Enter the alt-screen here, at
    // handshake time, because start() runs at componentComplete when the socket
    // may still be unconnected (the loopback fixture connects on a +50ms Timer)
    // — at handshake the device is provably connected.
    void handleHandshake(QSize s, tui::ColorTier t)
    {
        setColorTier(t);
        m_size = s;
        if (!m_handshakeDone) {
            m_handshakeDone = true;
            if (m_altScreen && m_device)
                m_device->write(tui::kEnterAlt);   // enter alt screen + hide cursor
        }
        emit sizeChanged();                        // unconditional: first render trigger
    }

    static QJsonObject parseJson(const QByteArray& payload)
    {
        const auto doc = QJsonDocument::fromJson(payload);
        return doc.isObject() ? doc.object() : QJsonObject{};
    }

    static tui::ColorTier parseTier(const QString& name)
    {
        const QString n = name.toLower().trimmed();
        if (n == "mono" || n == "0")
            return tui::ColorTier::Mono;
        if (n == "256" || n == "ansi256")
            return tui::ColorTier::Ansi256;
        if (n == "truecolor" || n == "true" || n == "24bit" || n == "24")
            return tui::ColorTier::Truecolor;
        return tui::ColorTier::Ansi16;            // default / "16" / unknown
    }

    QPointer<QIODevice> m_device;
    QSize               m_size{80, 24};
    tui::ColorTier      m_tier = tui::ColorTier::Ansi16;
    QByteArray          m_restore;
    QByteArray          m_rx;                  // inbound accumulator (framed)
    bool                m_handshakeDone = false;
    bool                m_altScreen     = false;
    bool                m_peerGone      = false;   // readChannelFinished fired
};
