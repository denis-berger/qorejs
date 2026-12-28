#pragma once

#include "tui/terminal/ansi-tty.h"
#include "tui/terminal/stream-ansi-tty.h"
#include "tui/terminal/telnet-ansi-tty.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QIODevice>
#include <QPointer>
#include <QTimer>

// AutoTty — the host's default ttyDevice wrapper: it owns the device, reads
// NOTHING until the peer speaks, and picks the wire protocol by the FIRST
// inbound byte — 0x01 to 0x03 is the type of a frame, so a qorejs stream peer
// (StreamTty); anything else is a stock telnet client (TelnetTty), which opens
// with 0xFF (IAC) or with what its user types.
// A silent peer is decided telnet after a second: a stream client must speak
// first (its handshake IS the protocol), and a passive telnet client waits
// for the server to offer. Over a slow link that may be wrong: when a handshake
// comes after all, the peer is a stream one from then on. One port serves both;
// the host does no sniffing of its own (a host-side peek races the tty's
// readyRead — the buffered first bytes would be seen by nobody: this class
// decides where bytes are consumed, so it cannot miss them).
//
// Until the decision, the tty mirrors StreamTty's not-ready state (ready()
// false, size 80x24): nothing renders, exactly as a framed peer that has not
// handshaked. Host knobs set pre-decision (restore sequence, alt-screen) are
// held and forwarded. Writes are dropped — nothing can render before ready()
// anyway.
//
// The chosen tty becomes a CHILD of this one and takes the device over
// (reparented again); its TuiAnsiTty signals are re-emitted so the terminal
// wiring above this class never learns a swap happened. Header-only for the
// same reason StreamTty/TelnetTty are: no signals of its own.
class AutoTty : public TuiAnsiTty {
public:
    explicit AutoTty(QIODevice* device, QObject* parent = nullptr)
        : TuiAnsiTty(parent), m_device(device)
    {
        Q_ASSERT(device);
        device->setParent(this);
        // This connection is made BEFORE the document exists, so it sits
        // BETWEEN JsSession's attribution brackets (connected around it on the
        // device) — it must stay AutoTty's job to READ the device forever: an
        // inner tty connects its own reader in decide(), which lands AFTER the
        // brackets (outside the session's log scope). It reads only leftovers
        // (we consume the bytes first) — a no-op.
        connect(device, &QIODevice::readyRead, this, [this] {
            if (!m_device)
                return;
            const QByteArray bytes = m_device->readAll();
            if (bytes.isEmpty())
                return;                       // spurious; wait for real bytes
            if (m_guessed && bytes.startsWith(kHandshake))
                forgetGuess();
            m_guessed = false;
            if (m_inner)
                inject(bytes);
            else
                decide(quint8(bytes[0]) < 1 || quint8(bytes[0]) > 3, bytes);
        });
        connect(device, &QIODevice::readChannelFinished, this, [this] {
            if (!m_device || m_inner)
                return;                       // the inner tty's handler wins
            emit closed();                    // dropped before any byte arrived
        });
        // A PASSIVE telnet client (busybox telnet, some terminal apps) never
        // opens with IAC — it waits for the server to speak first. A qorejs
        // stream peer speaks first (its handshake is the protocol), so silence
        // past this window is read as telnet: send the negotiation offer.
        QTimer::singleShot(1000, this, [this] {
            if (m_device && !m_inner) {
                m_guessed = true;
                decide(true, {});
            }
        });
    }

    // Everything below forwards once decided; pre-decision values are held.
    bool write(const QByteArray& ansi) override
    { return m_inner ? m_inner->write(ansi) : false; }
    QSize size() const override { return m_inner ? m_inner->size() : QSize(80, 24); }
    tui::ColorTier colorTier() const override
    { return m_inner ? m_inner->colorTier() : tui::ColorTier::Ansi16; }
    bool isInteractive() const override { return true; }
    bool ready() const override { return m_inner && m_inner->ready(); }
    void setRawMode(bool on) override { if (m_inner) m_inner->setRawMode(on); }
    void setAltScreen(bool a) override
    {
        m_altScreen = a;
        if (m_inner) m_inner->setAltScreen(a);
    }
    void start() override { if (m_inner) m_inner->start(); }
    void stop() override { if (m_inner) m_inner->stop(); }
    void setRestoreSequence(const QByteArray& seq) override
    {
        m_restore = seq;
        if (m_inner) m_inner->setRestoreSequence(seq);
    }

private:
    // How a handshake frame starts: its type, and a length below 64 kB. Nobody
    // types that.
    static constexpr QByteArrayView kHandshake{"\x03\0\0", 3};

    void forgetGuess()
    {
        m_device->setParent(this);       // or it would go with the wrapper
        delete m_inner;
        m_inner = nullptr;
    }

    // Telnet-vs-stream decision + the handoff of the sniffed first read.
    void decide(bool telnet, const QByteArray& first)
    {
        // The inner tty takes the device (StreamTty/TelnetTty reparent it to
        // themselves); the inner tty is ours, so ~AutoTty still reclaims all.
        m_inner = telnet ? static_cast<TuiAnsiTty*>(new TelnetTty(m_device, this))
                         : static_cast<TuiAnsiTty*>(new StreamTty(m_device, this));
        m_telnet = telnet;
        m_inner->setAltScreen(m_altScreen);
        if (!m_restore.isEmpty())
            m_inner->setRestoreSequence(m_restore);
        connect(m_inner, &TuiAnsiTty::dataReceived,     this, &TuiAnsiTty::dataReceived);
        connect(m_inner, &TuiAnsiTty::sizeChanged,      this, &TuiAnsiTty::sizeChanged);
        connect(m_inner, &TuiAnsiTty::colorTierChanged, this, &TuiAnsiTty::colorTierChanged);
        connect(m_inner, &TuiAnsiTty::restarted,        this, &TuiAnsiTty::restarted);
        connect(m_inner, &TuiAnsiTty::closed,           this, &TuiAnsiTty::closed);
        inject(first);
    }

    void inject(const QByteArray& bytes)
    {
        if (m_telnet)
            static_cast<TelnetTty*>(m_inner)->inject(bytes);
        else
            static_cast<StreamTty*>(m_inner)->inject(bytes);
    }

    QPointer<QIODevice> m_device;
    TuiAnsiTty* m_inner = nullptr;      // not QPointer: it is our child
    QByteArray  m_restore;
    bool        m_telnet    = false;
    bool        m_guessed   = false;    // telnet, because nothing came
    bool        m_altScreen = false;
};
