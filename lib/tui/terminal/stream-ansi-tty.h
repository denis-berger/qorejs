#pragma once

#include "tui/render/ansi-emitter.h"     // ColorTier
#include "tui/terminal/device-ansi-tty.h"
#include "tui/terminal/restore-sequences.h"

#include <QByteArray>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QLatin1StringView>
#include <QSize>

#include <utility>

// A terminal at the other end of an open QIODevice, usually a socket: a client of --serve, or the
// Terminal element of Wui. The device comes from the host (Screen.ttyDevice), so Tui needs no Qt
// Network, and there can be any number of these on one event loop.
//
// ANSI goes out as it is. From the client come frames, since keys may be any bytes:
//
//     type (1 byte)   length (4 bytes, big-endian)   payload
//
//   0x01 keys       the bytes of the keys
//   0x02 resize     JSON {"cols","rows"}
//   0x03 handshake  JSON {"cols","rows","tier"}. The first frame of a client: before it nothing is
//                   drawn (ready()), a resize does not do. A second one is from a peer that has nothing
//                   any more (a page that was reloaded): everything is sent to it again
//
// Another type, or more than 1 MiB, ends the connection: there is no way to find the next frame.
//
// It owns the device. stop() restores the terminal of the client, also if the connection stays open.
//
// No Q_OBJECT: it has no signals of its own, and so there is no .cpp file.
class StreamTty : public DeviceTty {
public:
    explicit StreamTty(QIODevice* device, QObject* parent = nullptr)
        : DeviceTty(device, parent)
    {
        connect(device, &QIODevice::readyRead, this, [this] {
            inject(receive());
        });
        connect(device, &QIODevice::readChannelFinished, this, [this] {
            // What is still in the device. A last frame that is complete counts.
            inject(receive());
            giveUp();            // stop() won't block on a dead socket
        });
    }

    // Also for what AutoTty has read already.
    void inject(const QByteArray& rx)
    {
        if (m_peerGone)
            return;
        m_rx += rx;
        processRx();
    }

    bool write(const QByteArray& ansi) override { return send(ansi); }
    QSize size() const override { return m_size; }
    tui::ColorTier colorTier() const override { return m_tier; }
    bool isInteractive() const override { return true; }   // runs the input pipeline
    bool ready() const override { return m_handshakeDone; } // §7.1: gated on handshake
    void setRawMode(bool) override {}      // client owns its termios
    void setAltScreen(bool a) override { m_altScreen = a; }  // remembered for the handshake enter
    void start() override {}               // device is already open; enter fires at handshake
    // Restores the terminal of the client, once.
    void stop() override { sendRestore(); }
    void setRestoreSequence(const QByteArray& seq) override { m_restore = seq; }

private:
    // From a resize frame. Does not make it ready.
    void setSize(QSize s)
    {
        if (m_size == s)
            return;
        m_size = s;
        emit sizeChanged();
    }
    // On a change TuiTerminal has to send every cell again.
    void setColorTier(tui::ColorTier t)
    {
        if (m_tier != t) {
            m_tier = t;
            emit colorTierChanged();
        }
    }

    static constexpr quint8 kTypeKeys       = 0x01;
    static constexpr quint8 kTypeResize     = 0x02;
    static constexpr quint8 kTypeHandshake  = 0x03;
    // A wrong length must not take all the memory. Real ones are small.
    static constexpr quint32 kMaxFramePayload = 1024 * 1024;

    // All frames that are complete in m_rx.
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
                giveUp();
                return;
            }
            if (m_rx.size() < 5 + int(len))
                return;                          // need the full payload
            const QByteArray payload = m_rx.mid(5, int(len));
            m_rx.remove(0, 5 + int(len));
            dispatchFrame(type, payload);
        }
    }

    void dispatchFrame(quint8 type, const QByteArray& payload)
    {
        switch (type) {
        case kTypeKeys:
            emit dataReceived(payload);          // raw keystrokes -> KeyParser
            break;
        case kTypeResize: {
            const auto o = parseJson(payload);
            if (o.contains(QLatin1String("cols")) && o.contains(QLatin1String("rows")))
                setSize(QSize(o.value(QLatin1String("cols")).toInt(qMax(1, m_size.width())),
                              o.value(QLatin1String("rows")).toInt(qMax(1, m_size.height()))));
            break;
        }
        case kTypeHandshake: {
            const auto o = parseJson(payload);
            const int cols = o.value(QLatin1String("cols")).toInt(m_size.width());
            const int rows = o.value(QLatin1String("rows")).toInt(m_size.height());
            const tui::ColorTier tier = parseTier(o.value(QLatin1String("tier")).toString());
            handleHandshake(QSize(qMax(1, cols), qMax(1, rows)), tier);
            break;
        }
        default:
            m_rx.clear();
            giveUp();                            // unknown frame type
            break;
        }
    }

    // The colors first, as the first frame needs them. The size not with setSize(): that does
    // nothing for a client of exactly 80 x 24, which would never get a frame. The alternate screen
    // is entered here, since at start() the socket may not be connected yet.
    void handleHandshake(QSize s, tui::ColorTier t)
    {
        setColorTier(t);
        m_size = s;
        if (m_altScreen)
            send(tui::kEnterAlt);                  // enter alt screen + hide cursor
        if (std::exchange(m_handshakeDone, true))
            emit restarted();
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

    QSize          m_size{80, 24};
    tui::ColorTier m_tier = tui::ColorTier::Ansi16;
    QByteArray     m_rx;                  // inbound accumulator (framed)
    bool           m_handshakeDone = false;
    bool           m_altScreen     = false;
};
