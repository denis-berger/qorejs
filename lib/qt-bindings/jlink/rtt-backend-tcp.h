#pragma once

#include "rtt-backend.h"

#include <QHash>
#include <QString>
#include <QTimer>

class QTcpSocket;

// RTT over openocd's `rtt server`: one socket per channel, raw bytes in both directions. In openocd:
//
//     rtt setup 0x20000000 0x40000 "SEGGER RTT"
//     rtt start
//     rtt server start 9090 0
//     rtt server start 9091 1
//
// openocd sends what a socket brings to the down channel with the number of its up channel.
// `channel(0, 1)` cannot be had over it: registerChannel() warns, and write() refuses.
class TcpBackend : public RttBackend {
    Q_OBJECT

public:
    explicit TcpBackend(QObject* parent = nullptr);
    ~TcpBackend() override;

    bool open(const QVariantMap& opts, QString* err) override;
    void close() override;
    bool isOpen() const override;
    void registerChannel(int up, int down) override;
    qint64 write(int down, const QByteArray& data) override;
    QString describe() const override;

private:
    void onSocketDown(int channel, const QString& why);
    void goFatal();

    QString m_host;
    QHash<int, int> m_ports;            // channel -> TCP port
    QHash<int, QTcpSocket*> m_socks;    // channel -> socket
    QHash<int, int> m_downMap;          // up -> down, for the equality check

    bool m_closing = false;
    bool m_fatalEmitted = false;
    // Set by the first channel that goes; the others get a moment to deliver.
    QString m_downReason;
    QTimer m_lastWords;
};
