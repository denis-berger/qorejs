#pragma once

#include "rtt-backend.h"

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QTimer>

// RTT through the J-Link library, without openocd. It polls: at the base interval while there is
// traffic, more and more rarely when nothing comes, and at once after a write(), so that a key press
// echoes. An idle target costs about ten wakeups a second.
//
// The target's down buffer is small (16 bytes by default) and does not tell when it has room: what
// does not fit is kept and follows with the next polls.
//
// All of it on the thread of the session: its tracker is thread_local.
class JLinkBackend : public RttBackend {
    Q_OBJECT

public:
    explicit JLinkBackend(QObject* parent = nullptr);
    ~JLinkBackend() override;

    bool open(const QVariantMap& opts, QString* err) override;
    void close() override;
    bool isOpen() const override { return m_open; }
    void registerChannel(int up, int down) override;
    qint64 write(int down, const QByteArray& data) override;
    QString describe() const override;
    void setPollInterval(int ms) override;

private:
    // What open() takes from the option map, checked before the probe is touched.
    struct Options {
        QString device;
        int interface = 1;          // TIF_Select: 0 JTAG, 1 SWD
        int speedKhz = 4000;        // 0: the DLL chooses
        bool hasSerial = false;
        quint32 serial = 0;
    };
    static bool parse(const QVariantMap& opts, Options* out, QString* err);

    void tick();
    bool flush(int down);
    void goFatal(const QString& message);
    // Lets the library go without a signal, for close() and for the way down.
    void shutdownLink();

    QTimer m_timer;
    bool m_open = false;
    bool m_fatalEmitted = false;

    int m_baseInterval = 10;    // the floor, from RttSession::pollInterval
    int m_emptyTicks = 0;

    QList<int> m_upChannels;
    QHash<int, int> m_errStreak;    // up channel -> failed reads in a row

    struct Unsent {
        QByteArray bytes;
        QElapsedTimer waiting;      // since the target last took some
    };
    QHash<int, Unsent> m_unsent;    // down channel -> what did not fit yet
    QString m_device;
    int m_speedKhz = 4000;
};
