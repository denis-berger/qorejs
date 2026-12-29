#pragma once

#include "tui/render/ansi-emitter.h"     // ColorTier
#include "tui/terminal/device-ansi-tty.h"
#include "tui/terminal/restore-sequences.h"

#include <QByteArray>
#include <QIODevice>
#include <QSize>
#include <QTimer>

#include <utility>

// A terminal at the other end of a telnet connection (RFC 854, 855; size: NAWS, RFC 1073; type: TTYPE,
// RFC 1091), for the telnet clients there are. Like StreamTty over any open QIODevice, which it owns.
//
//   out   ANSI, with each 0xFF doubled (IAC IAC)
//   in    keys. IAC IAC is a 0xFF, CR LF and CR NUL are Enter, IAC IP is Ctrl+C. Commands are answered
//
// The negotiation gives a terminal in raw mode: WILL ECHO and WILL SUPPRESS-GO-AHEAD, so the client
// does not echo and sends each key at once, DO NAWS and DO TTYPE for size and colors. Anything else
// is refused: WONT for a DO, DONT for a WILL. DO ECHO and DO SGA answer our offer, and an answer
// gets no answer (RFC 1143), nor do WONT and DONT.
//
// It is ready with the first NAWS. A client that never sends one gets 80 x 24 after 1.5 s.
//
// stop() restores the terminal and takes the offer back, for the line editing of the client.
//
// No Q_OBJECT, like StreamTty.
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
        // A client need not answer DO NAWS. And it may be silent: then the negotiation starts here.
        // Not in the constructor, where the device may still be connecting.
        QTimer::singleShot(1500, this, [this] {
            if (!m_device)
                return;
            sendNegotiation();
            if (!m_ready)
                becomeReady();
        });
    }

    // Bytes of the client, also those AutoTty has read already. They show that the device is open,
    // so the negotiation can go out.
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

    // Once, at the first sign that the device is open: something came in, something is to be drawn,
    // or the time is over.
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

    // Emits sizeChanged() in any case, as StreamTty::handleHandshake() does.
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

    // See the top.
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
            // [24, IS, "TERM..."]. The name says which colors there are.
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
