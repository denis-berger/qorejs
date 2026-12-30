#pragma once

#include <QJSValue>
#include <QUdpSocket>
#include <QtQmlIntegration>
#include "gc-pin.h"

class EventTracker;

// QUdpSocket for scripts. It keeps the process while it is bound.
//
// readDatagram() returns the data only, JS has no output parameters; receiveDatagram() returns the
// sender with it.
//
// BindMode is repeated here, since Qt declares it without a Q_ENUM. The other enums are inherited.
class JsUdpSocket : public QUdpSocket {
    Q_OBJECT
    QML_NAMED_ELEMENT(UdpSocket)

public:
    enum BindMode {
        DefaultForPlatform = QAbstractSocket::DefaultForPlatform,
        ShareAddress       = QAbstractSocket::ShareAddress,
        DontShareAddress   = QAbstractSocket::DontShareAddress,
        ReuseAddressHint   = QAbstractSocket::ReuseAddressHint,
    };
    Q_ENUM(BindMode)

    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsUdpSocket();
    ~JsUdpSocket() override;

    Q_INVOKABLE bool bind(int port, int mode = int(QAbstractSocket::DefaultForPlatform));
    // As Qt's bind(address, port, mode). bindAddress() is its older name here.
    Q_INVOKABLE bool bind(const QString& address, int port,
                          int mode = int(QAbstractSocket::DefaultForPlatform))
        { return bindAddress(address, port, mode); }
    Q_INVOKABLE bool bindAddress(const QString& address, int port,
                                  int mode = int(QAbstractSocket::DefaultForPlatform));

    Q_INVOKABLE qint64 writeDatagram(const QJSValue& data,
                                      const QString& host, int port);
    Q_INVOKABLE QByteArray readDatagram();
    // { data, senderAddress, senderPort, destinationAddress, destinationPort }, or null when nothing
    // is pending.
    Q_INVOKABLE QJSValue receiveDatagram();

    Q_INVOKABLE bool hasPendingDatagrams() const { return QUdpSocket::hasPendingDatagrams(); }
    Q_INVOKABLE qint64 pendingDatagramSize() const { return QUdpSocket::pendingDatagramSize(); }

    Q_INVOKABLE int     state() const       { return QAbstractSocket::state(); }
    Q_INVOKABLE int     error() const       { return QAbstractSocket::error(); }
    Q_INVOKABLE QString errorString() const { return QAbstractSocket::errorString(); }

    Q_INVOKABLE qint64 bytesAvailable() const  { return QIODevice::bytesAvailable(); }
    Q_INVOKABLE QString localAddress() const   { return QAbstractSocket::localAddress().toString(); }
    Q_INVOKABLE int     localPort() const      { return QAbstractSocket::localPort(); }

    Q_INVOKABLE void close() { releaseTracker(); QUdpSocket::close(); }
    Q_INVOKABLE void abort() { releaseTracker(); QAbstractSocket::abort(); }

private:
    void retainTracker()  { m_alive.begin(this, s_tracker); }
    void releaseTracker() { m_alive.end(this, s_tracker); }

    static thread_local EventTracker* s_tracker;
    KeepAlive m_alive;          // while it is bound
};
