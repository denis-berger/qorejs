#pragma once

#include "rtt-backend.h"

#include <QList>
#include <QTimer>

// JLinkBackend — RTT straight off the probe, through SEGGER's libjlinkarm.so.
// No openocd in the loop.
//
// THE ONLY CLASS IN THIS PLUGIN THAT OWNS A QTimer, and the reason RttBackend
// exists at all: RTT has no readiness signal. RTTERMINAL_Read returns
// bytes-available-now, so the only way to notice new data is to ask. The TCP
// backend must NOT have a timer (readyRead is free), and an `if` inside the
// session would have put one in the wrong object.
//
// Polling is adaptive rather than fixed, so an idle target costs ~10 wakeups/s
// while a busy one is serviced at the base interval: any read that returned
// bytes drops back to the floor, a run of empty ticks doubles the interval up to
// a ceiling, and a write() resets to the floor immediately so a keystroke echoes
// without waiting out the backoff.
//
// All polling and all emission stay on the owning thread (quirk #22:
// s_tracker is thread_local, so a worker-thread poller must never touch it).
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
    void tick();
    void goFatal(const QString& message);
    // Stop the timer and let the DLL go, without emitting anything. Shared by
    // close() and the fatal path.
    void shutdownLink();

    QTimer m_timer;
    bool m_open = false;
    bool m_fatalEmitted = false;

    int m_baseInterval = 10;    // the floor, from RttSession::pollInterval
    int m_emptyTicks = 0;
    int m_errStreak = 0;

    QList<int> m_upChannels;
    QString m_device;
    int m_speedKhz = 4000;
};
