#pragma once

#include "tui/terminal/ansi-tty.h"
#include "tui/terminal/stream-ansi-tty.h"
#include "tui/terminal/telnet-ansi-tty.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QIODevice>
#include <QPointer>
#include <QTimer>

// Finds out by the first byte what is at the other end of a device, so that one port serves both:
// 0x01 to 0x03 is the type of a frame, a StreamTty then; anything else is from telnet, which starts
// with 0xFF (IAC) or with what its user types.
//
// Who is silent for a second is taken for telnet: a client of the other kind has to speak first,
// but one of telnet may wait for the server. On a slow link that can be wrong. If a handshake comes
// after all, it is a StreamTty from then on.
//
// Not for the host to do: what it had read would be missing here. Until it is decided nothing is
// drawn (ready()). The terminal that is chosen is a child of this one, takes the device over, and
// its signals are passed on. No Q_OBJECT, like StreamTty.
class AutoTty : public TuiAnsiTty {
public:
    explicit AutoTty(QIODevice* device, QObject* parent = nullptr)
        : TuiAnsiTty(parent), m_device(device)
    {
        Q_ASSERT(device);
        device->setParent(this);
        // Made before the document exists, so between the two connections by which JsSession knows
        // whose log records are written while keys are read. That of the chosen terminal comes
        // later, outside of them. So all reading stays here, and that one finds nothing left.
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
        // Silent: telnet. This sends the negotiation.
        QTimer::singleShot(1000, this, [this] {
            if (m_device && !m_inner) {
                m_guessed = true;
                decide(true, {});
            }
        });
    }

    // Passed on. What is set before the decision is kept for later.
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

    void decide(bool telnet, const QByteArray& first)
    {
        // It becomes the parent of the device, and this is its parent.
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
