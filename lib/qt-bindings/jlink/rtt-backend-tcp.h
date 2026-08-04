#pragma once

#include "rtt-backend.h"

#include <QHash>
#include <QString>

class QTcpSocket;

// TcpBackend — RTT over openocd's `rtt server` channel pipes.
//
// openocd's manual: "Channels are exposed via raw TCP/IP connections. One or
// more RTT servers can be assigned to each channel." Raw bidirectional byte
// pipe, no framing, so this backend is a socket per channel and nothing else.
// Set up on the openocd side with:
//
//     rtt setup 0x20000000 0x40000 "SEGGER RTT"
//     rtt start
//     rtt server start 9090 0
//     rtt server start 9091 1
//
// NO QTimer here, by design (see RttBackend): QTcpSocket::readyRead is free.
//
// CONSTRAINT worth knowing: an openocd rtt server routes socket input to the
// down channel with the SAME index as its up channel, so `channel(0, 1)` — up
// on 0, down on 1 — is not expressible over this transport. registerChannel()
// warns and refuses the write rather than silently sending to the wrong place.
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

    QString m_host;
    QHash<int, int> m_ports;            // channel -> TCP port
    QHash<int, QTcpSocket*> m_socks;    // channel -> socket
    QHash<int, int> m_downMap;          // up -> down, for the equality check

    bool m_closing = false;
    // Every socket fires disconnected() as we tear the others down, so without
    // this one dropped connection would produce a burst of fatal()s.
    bool m_fatalEmitted = false;
};
