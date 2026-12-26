#pragma once

#include "tui/render/ansi-emitter.h"     // ColorTier
#include "tui/terminal/device-ansi-tty.h"
#include "tui/terminal/restore-sequences.h"

#include <QByteArray>
#include <QIODevice>
#include <QSize>
#include <QTimer>

#include <utility>

// TelnetTty — a TuiAnsiTty speaking the telnet wire protocol (RFC 854/855;
// NAWS RFC 1073; TTYPE RFC 1091) over any open QIODevice: the sock-level
// twin of StreamTty for STOCK telnet clients (plans/done/005-interactive-hosting.md
// remainder 2 — "D's remote/multiplexed transport half"). The host detects a
// telnet peer (its first inbound byte is IAC; a qorejs stream client's first
// frame byte is a type 0x01-0x03) and asks the Screen for this wrapper via
// `ttyProtocol: "telnet"` — same ttyDevice initial-property seam, so nothing
// else in lib/tui changes.
//
// What the tty does on both sides of the wire:
//   outbound  ANSI as-is, with every 0xFF doubled (IAC IAC) — the escaping
//             telnet requires of payload data;
//   inbound   a small state machine: negotiation commands are answered per a
//             fixed policy (below), subnegotiations update size/TERM, and
//             plain bytes are keystrokes (dataReceived) — IAC IAC is a literal
//             0xFF key byte, CR LF and CR NUL are the Enter key, and an interrupt
//             (IAC IP) is Ctrl-C.
//
// Negotiation policy (character-at-a-time remote screen, the telnet analogue
// of raw mode): offer WILL ECHO + WILL SUPPRESS-GO-AHEAD (the client stops
// line-buffering and local-echo) and ask DO NAWS (size + resizes) and DO
// TTYPE (TERM, mapped to a color tier; a client that WILL tell it is asked for it
// with SB TTYPE SEND). Everything else is refused: a DO for anything unoffered
// gets WONT, a WILL for anything unasked gets DONT. DO ECHO and DO SGA are the
// answers to our offer, and an answer is not answered (RFC 1143), nor are
// WONT/DONT.
//
// Readiness (the §7.1 contract, telnet shape): a socket cannot answer
// size()/colorTier() synchronously, so start() does not imply ready. The tty
// becomes ready on the FIRST NAWS (that sets the size and renders the first
// frame); a client that never answers DO NAWS is covered by a one-shot
// fallback timer — ready at the standing size (80x24), with the same
// unconditional sizeChanged emit the StreamTty handshake uses (an exactly-80x24
// client would otherwise stay blank).
//
// Lifetime mirrors StreamTty: owns the device (reparented), stop() writes the
// registered restore sequence (escaped) preceded by WONT ECHO / WONT SGA so
// the client's local line editing comes back, and a dropped connection
// (readChannelFinished) surfaces as closed(). Header-only for the same reason
// StreamTty is: no signals of its own, so no Q_OBJECT/moc.
class TelnetTty : public DeviceTty {
public:
    explicit TelnetTty(QIODevice* device, QObject* parent = nullptr)
        : DeviceTty(device, parent)
    {
        connect(device, &QIODevice::readyRead, this, [this] {
            inject(receive());
        });
        connect(device, &QIODevice::readChannelFinished, this, [this] {
            inject(receive());
            giveUp();
        });
        // Not every client answers DO NAWS (some minimal ones do not); become
        // ready anyway rather than painting nothing forever. The timer also
        // retries the negotiation — the ctor must NOT write (the device may
        // still be connecting; StreamTty's ctor writes nothing either).
        QTimer::singleShot(1500, this, [this] {
            if (!m_device)
                return;
            sendNegotiation();
            if (!m_ready)
                becomeReady();
        });
    }

    // Bytes from the peer: also those that arrived BEFORE this tty was
    // constructed (AutoTty's sniffed first read). They prove that the device is
    // open, so the negotiation goes out.
    void inject(const QByteArray& rx)
    {
        if (m_peerGone)
            return;
        sendNegotiation();
        QByteArray keys;
        auto sendKeys = [&] {
            if (!keys.isEmpty())
                emit dataReceived(std::exchange(keys, {}));
        };
        for (const char ch : rx) {
            const quint8 b = quint8(ch);
            switch (m_state) {
            case Data:
                if (b == kIac) {
                    m_state = Command;
                } else if (m_afterCr && (b == '\n' || b == 0)) {
                    m_afterCr = false;              // Enter is CR LF or CR NUL
                } else {
                    m_afterCr = (b == '\r');
                    keys.append(ch);
                }
                break;
            case Command:
                m_state = Data;
                if (b == kIac) {
                    keys.append(ch);                // IAC IAC is a 0xFF
                } else if (b == kIp) {
                    keys.append(char(0x03));
                } else if (b == kSb) {
                    m_sub.clear();
                    m_state = Sub;
                } else if (b >= kWill) {            // WILL, WONT, DO, DONT
                    m_verb  = b;
                    m_state = Option;
                }                                   // NOP, AYT, ...: ignored
                break;
            case Option:
                m_state = Data;
                sendKeys();
                handleCmd(m_verb, b);
                break;
            case Sub:
                if (b == kIac)
                    m_state = SubCommand;
                else
                    appendSub(ch);
                break;
            case SubCommand:
                m_state = Sub;
                if (b == kIac) {
                    appendSub(ch);                  // a 255 inside
                } else if (b == kSe) {
                    m_state = Data;
                    sendKeys();
                    handleSub(m_sub);
                }
                break;
            }
        }
        sendKeys();
    }

    bool write(const QByteArray& ansi) override
    {
        sendNegotiation();      // the first render is the first OPEN device proof
        if (!ansi.contains(char(0xff)))          // the common case: plain ANSI
            return send(ansi);
        QByteArray esc = ansi;                   // payload 0xFF must be doubled
        int at = 0;
        while ((at = esc.indexOf(char(0xff), at)) >= 0) {
            esc.insert(at + 1, char(0xff));
            at += 2;
        }
        return send(esc);
    }
    QSize size() const override { return m_size; }
    tui::ColorTier colorTier() const override { return m_tier; }
    bool isInteractive() const override { return true; }
    bool ready() const override { return m_ready; }
    void setRawMode(bool) override {}           // ECHO/SGA negotiation IS the raw mode
    void setAltScreen(bool a) override { m_altScreen = a; }
    void start() override {}                    // device is already open
    void stop() override
    {
        if (!m_restore.isEmpty()) {
            send(cmd3(kWont, kOptEcho));        // give local line editing back
            send(cmd3(kWont, kOptSga));
            sendRestore();
        }
    }
    void setRestoreSequence(const QByteArray& seq) override { m_restore = seq; }

private:
    // Telnet constants (RFC 854/1091/1073).
    static constexpr quint8 kIac   = 255, kDont = 254, kDo = 253,
                            kWont  = 252, kWill = 251, kSb = 250, kIp = 244, kSe = 240;
    static constexpr quint8 kOptEcho = 1, kOptSga = 3, kOptTtype = 24, kOptNaws = 31;
    static constexpr quint8 kTtypeIs = 0, kTtypeSend = 1;

    enum State {
        Data,
        Command,      // after IAC
        Option,       // after IAC WILL / WONT / DO / DONT
        Sub,          // after IAC SB
        SubCommand,   // after an IAC in there
    };

    static QByteArray cmd3(quint8 cmd, quint8 opt)
    {
        QByteArray b;
        b.append(char(kIac)).append(char(cmd)).append(char(opt));
        return b;
    }

    // Ask for what a remote screen needs (see the negotiation policy above):
    // WILL ECHO + WILL SGA (character-at-a-time, the raw-mode analogue) and
    // DO NAWS + DO TTYPE. Idempotent, and deliberately NOT called from the
    // ctor — the wrapped device may still be connecting (StreamTty's ctor
    // writes nothing for the same reason). Fired at the first sign the device
    // is open: first inbound bytes, first render write, or the fallback timer.
    void sendNegotiation()
    {
        if (m_negotiated || !m_device)
            return;
        m_negotiated = true;
        send(cmd3(kWill, kOptEcho));
        send(cmd3(kWill, kOptSga));
        send(cmd3(kDo, kOptNaws));
        send(cmd3(kDo, kOptTtype));
    }

    // The readiness transition (see class comment). sizeChanged is emitted
    // unconditionally, mirroring StreamTty::handleHandshake (the same-value
    // short-circuit trap).
    void becomeReady()
    {
        if (m_ready)
            return;
        m_ready = true;
        if (m_altScreen)
            send(tui::kEnterAlt);
        emit sizeChanged();
    }

    // What we ask for is short. A peer that goes on is not kept in memory.
    void appendSub(char ch)
    {
        if (m_sub.size() < 256)
            m_sub.append(ch);
    }

    // See the negotiation policy above.
    void handleCmd(quint8 verb, quint8 opt)
    {
        if (verb == kDo && opt != kOptEcho && opt != kOptSga) {
            send(cmd3(kWont, opt));
        } else if (verb == kWill && opt == kOptTtype) {
            QByteArray ask;
            ask.append(char(kIac)).append(char(kSb)).append(char(kOptTtype)).append(char(kTtypeSend))
               .append(char(kIac)).append(char(kSe));
            send(ask);
        } else if (verb == kWill && opt != kOptNaws) {
            send(cmd3(kDont, opt));
        }
    }

    // The content of a subnegotiation, between SB and IAC SE.
    void handleSub(const QByteArray& sub)
    {
        if (sub.size() == 5 && quint8(sub[0]) == kOptNaws) {
            // NAWS: [31, colsHi, colsLo, rowsHi, rowsLo], 0 = the client does not know
            const int cols = (quint8(sub[1]) << 8) | quint8(sub[2]);
            const int rows = (quint8(sub[3]) << 8) | quint8(sub[4]);
            m_size = QSize(cols > 0 ? cols : m_size.width(), rows > 0 ? rows : m_size.height());
            if (m_ready)
                emit sizeChanged();                 // a resize of a live screen
            else
                becomeReady();                      // emits sizeChanged itself
        } else if (sub.size() > 2 && quint8(sub[0]) == kOptTtype && quint8(sub[1]) == kTtypeIs) {
            // TTYPE: [24, IS, "TERM..."]. Map TERM to a tier the way the §7.1
            // handshake's "tier" field does.
            const QString term = QString::fromLatin1(sub.mid(2)).toLower();
            if (term.contains(QLatin1String("truecolor")) || term.contains(QLatin1String("24bit"))
                || term.contains(QLatin1String("direct")))
                setColorTier(tui::ColorTier::Truecolor);
            else if (term.contains(QLatin1String("256color")))
                setColorTier(tui::ColorTier::Ansi256);
            else if (term.contains(QLatin1String("mono")))
                setColorTier(tui::ColorTier::Mono);
        }
    }

    void setColorTier(tui::ColorTier t)
    {
        if (m_tier != t) {
            m_tier = t;
            emit colorTierChanged();
        }
    }

    QSize          m_size{80, 24};
    tui::ColorTier m_tier = tui::ColorTier::Ansi16;
    State          m_state = Data;
    quint8         m_verb  = 0;
    QByteArray     m_sub;
    bool           m_afterCr    = false;
    bool           m_ready      = false;
    bool           m_negotiated = false;
    bool           m_altScreen  = false;
};
