#pragma once

#include "tui/render/ansi-emitter.h"     // ColorTier
#include "tui/terminal/ansi-tty.h"
#include "tui/terminal/restore-sequences.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QIODevice>
#include <QPointer>
#include <QSize>
#include <QTimer>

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
//             0xFF key byte.
//
// Negotiation policy (character-at-a-time remote screen, the telnet analogue
// of raw mode): offer WILL ECHO + WILL SUPPRESS-GO-AHEAD (the client stops
// line-buffering and local-echo) and ask DO NAWS (size + resizes) and DO
// TTYPE (TERM, mapped to a color tier). Answers stay inside that set to avoid
// loops: a DO for anything unoffered gets WONT, a WILL for anything unasked
// gets DONT, WONT/DONT are just accepted (RFC 854 needs no reply).
//
// Readiness (the §7.1 contract, telnet shape): a socket cannot answer
// size()/colorTier() synchronously, so start() does not imply ready. The tty
// becomes ready on the FIRST NAWS (that sets the size and renders the first
// frame); a client that never answers DO NAWS is covered by a one-shot
// fallback timer — ready at the standing size (80x24), with the same
// unconditional sizeChanged emit the StreamTty handshake uses (the setSize
// same-value short-circuit would otherwise wedge an exactly-80x24 client
// blank).
//
// Lifetime mirrors StreamTty: owns the device (reparented), stop() writes the
// registered restore sequence (escaped) preceded by WONT ECHO / WONT SGA so
// the client's local line editing comes back, and a dropped connection
// (readChannelFinished) surfaces as closed(). Header-only for the same reason
// StreamTty is: no signals of its own, so no Q_OBJECT/moc.
class TelnetTty : public TuiAnsiTty {
public:
    explicit TelnetTty(QIODevice* device, QObject* parent = nullptr)
        : TuiAnsiTty(parent), m_device(device)
    {
        Q_ASSERT(device);
        device->setParent(this);   // take ownership — lifetime tied to the tty
        connect(device, &QIODevice::readyRead, this, [this] {
            if (!m_device)
                return;
            sendNegotiation();          // inbound proves the device is open
            m_rx += m_device->readAll();
            processRx();
        });
        connect(device, &QIODevice::readChannelFinished, this, [this] {
            if (!m_device)
                return;
            m_rx += m_device->readAll();
            processRx();
            m_peerGone = true;
            emit closed();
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

    // Feed bytes that arrived BEFORE this tty was constructed (AutoTty's
    // sniffed first read) through the normal parse path — inbound also counts
    // as proof the device is open (the negotiation goes out).
    void inject(const QByteArray& rx)
    {
        sendNegotiation();
        m_rx += rx;
        processRx();
    }

    void setSize(QSize s)
    {
        if (m_size == s)
            return;
        m_size = s;
        emit sizeChanged();
    }
    void setColorTier(tui::ColorTier t)
    {
        if (m_tier != t) {
            m_tier = t;
            emit colorTierChanged();
        }
    }

    bool write(const QByteArray& ansi) override
    {
        if (!m_device)
            return false;
        sendNegotiation();      // the first render is the first OPEN device proof
        if (!ansi.contains(char(0xff)))          // the common case: plain ANSI
            return m_device->write(ansi) >= 0;
        QByteArray esc = ansi;                   // payload 0xFF must be doubled
        int at = 0;
        while ((at = esc.indexOf(char(0xff), at)) >= 0) {
            esc.insert(at + 1, char(0xff));
            at += 2;
        }
        return m_device->write(esc) >= 0;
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
        if (m_device && !m_restore.isEmpty()) {
            writeRaw(cmd3(kWont, kOptEcho));    // give local line editing back
            writeRaw(cmd3(kWont, kOptSga));
            m_device->write(m_restore);
            if (!m_peerGone)
                m_device->waitForBytesWritten(200);
            m_restore.clear();
        }
    }
    void setRestoreSequence(const QByteArray& seq) override { m_restore = seq; }

private:
    // Telnet constants (RFC 854/1091/1073).
    static constexpr quint8 kIac   = 255, kDont = 254, kDo = 253,
                            kWont  = 252, kWill = 251, kSb = 250, kSe = 240;
    static constexpr quint8 kOptEcho = 1, kOptSga = 3, kOptTtype = 24, kOptNaws = 31;

    static QByteArray cmd3(quint8 cmd, quint8 opt)
    {
        QByteArray b;
        b.append(char(kIac)).append(char(cmd)).append(char(opt));
        return b;
    }
    void writeRaw(const QByteArray& b)
    {
        if (m_device)
            m_device->write(b);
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
        writeRaw(cmd3(kWill, kOptEcho));
        writeRaw(cmd3(kWill, kOptSga));
        writeRaw(cmd3(kDo, kOptNaws));
        writeRaw(cmd3(kDo, kOptTtype));
    }

    // The readiness transition (see class comment). sizeChanged is emitted
    // unconditionally, mirroring StreamTty::handleHandshake (the same-value
    // short-circuit trap).
    void becomeReady()
    {
        if (m_ready)
            return;
        m_ready = true;
        if (m_altScreen && m_device)
            m_device->write(tui::kEnterAlt);
        emit sizeChanged();
    }

    // Walk m_rx as a telnet byte stream: commands are consumed, sub-
    // negotiations update state, plain bytes accumulate into a keystroke
    // batch emitted when the run ends (keys stay contiguous). `i` is the
    // consume frontier: an incomplete trailing command (a segmentation can
    // split IAC from its verb) is KEPT for the next readyRead, exactly like
    // StreamTty keeps a partial frame.
    void processRx()
    {
        QByteArray keys;
        const int n = m_rx.size();
        int i = 0;
        auto hold = [&]() {                     // incomplete tail from i on
            if (!keys.isEmpty())
                emit dataReceived(keys);
            m_rx.remove(0, i);
        };
        while (i < n) {
            const quint8 b = quint8(m_rx[i]);
            if (b != kIac) {                        // plain keystroke byte
                keys.append(char(b));
                i++;
                continue;
            }
            if (!keys.isEmpty()) { emit dataReceived(keys); keys.clear(); }
            if (i + 1 >= n) { hold(); return; }     // IAC alone: wait for the verb
            const quint8 c = quint8(m_rx[i + 1]);
            if (c == kIac) {                        // IAC IAC = literal 0xFF key
                keys.append(char(0xff));
                i += 2;
                continue;
            }
            if (c == kSb) {                         // SB ... IAC SE
                int end = -1;
                for (int j = i + 2; j + 1 < n; j++)
                    if (quint8(m_rx[j]) == kIac && quint8(m_rx[j + 1]) == kSe) { end = j; break; }
                if (end < 0) { hold(); return; }    // truncated sub-negotiation
                handleSub(QByteArrayView(
                    reinterpret_cast<const char*>(m_rx.constData() + i + 2), end - i - 2));
                i = end + 2;
                continue;
            }
            if (c == kDo || c == kDont || c == kWill || c == kWont) {
                if (i + 2 >= n) { hold(); return; } // truncated option: wait
                handleCmd(c, quint8(m_rx[i + 2]));
                i += 3;
                continue;
            }
            i += 2;                                 // NOP/BRK/AYT/... 2-byte: ignore
        }
        m_rx.clear();
        if (!keys.isEmpty())
            emit dataReceived(keys);
    }

    // Answer inside the offered set only (see class comment): no reply loops.
    void handleCmd(quint8 c, quint8 opt)
    {
        if (c == kDo && (opt == kOptEcho || opt == kOptSga))
            writeRaw(cmd3(kWill, opt));
        else if (c == kDo)
            writeRaw(cmd3(kWont, opt));
        else if (c == kWill && !(opt == kOptNaws || opt == kOptTtype))
            writeRaw(cmd3(kDont, opt));
        // DONT / WONT: accepted silently (RFC 854 — no reply needed).
    }

    // SB payload (between SB and IAC SE). A literal 0xFF inside SB is IAC IAC
    // per RFC 855, but NAWS/TTYPE payloads never carry one, so it is taken
    // verbatim.
    void handleSub(QByteArrayView payload)
    {
        if (payload.size() >= 6 && quint8(payload[0]) == kOptNaws) {
            // NAWS: [31, 0, colsHi, colsLo, rowsHi, rowsLo]
            const int cols = (quint8(payload[2]) << 8) | quint8(payload[3]);
            const int rows = (quint8(payload[4]) << 8) | quint8(payload[5]);
            if (cols > 0 && rows > 0) {
                m_size = QSize(cols, rows);         // direct: becomeReady emits
                if (m_ready)
                    emit sizeChanged();             // a resize of a live screen
                else
                    becomeReady();
            }
        } else if (payload.size() > 2 && quint8(payload[0]) == kOptTtype) {
            // TTYPE: [24, IS, "TERM..."]. Map TERM to a tier the way the §7.1
            // handshake's "tier" field does.
            const QString term = QString::fromLatin1(payload.mid(2).toByteArray()).toLower();
            if (term.contains(QLatin1String("truecolor")) || term.contains(QLatin1String("24bit")))
                setColorTier(tui::ColorTier::Truecolor);
            else if (term.contains(QLatin1String("256color")))
                setColorTier(tui::ColorTier::Ansi256);
            else if (term.contains(QLatin1String("mono")))
                setColorTier(tui::ColorTier::Mono);
        }
    }

    QPointer<QIODevice> m_device;
    QSize               m_size{80, 24};
    tui::ColorTier      m_tier = tui::ColorTier::Ansi16;
    QByteArray          m_restore;
    QByteArray          m_rx;
    bool                m_ready      = false;
    bool                m_negotiated = false;
    bool                m_altScreen  = false;
    bool                m_peerGone   = false;
};
