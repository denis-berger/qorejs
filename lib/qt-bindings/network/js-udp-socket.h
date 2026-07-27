#pragma once

#include <QUdpSocket>
#include <QtQmlIntegration>
#include "gc-pin.h"

class EventTracker;

// JS-facing QUdpSocket wrapper. Retains the auto-quit tracker while
// bound so datagram receive scripts don't auto-quit.
//
// readDatagram() returns only the data (QByteArray → ArrayBuffer).
// Sender address/port are not returned — V4 can't handle output
// parameters. Use separate accessors if needed.
class JsUdpSocket : public QUdpSocket {
    Q_OBJECT
    QML_NAMED_ELEMENT(UdpSocket)

public:
    enum SocketState {
        UnconnectedState = QAbstractSocket::UnconnectedState,
        HostLookupState  = QAbstractSocket::HostLookupState,
        ConnectingState  = QAbstractSocket::ConnectingState,
        ConnectedState   = QAbstractSocket::ConnectedState,
        BoundState       = QAbstractSocket::BoundState,
        ClosingState     = QAbstractSocket::ClosingState,
        ListeningState   = QAbstractSocket::ListeningState,
    };
    Q_ENUM(SocketState)

    enum SocketError {
        ConnectionRefusedError      = QAbstractSocket::ConnectionRefusedError,
        RemoteHostClosedError       = QAbstractSocket::RemoteHostClosedError,
        HostNotFoundError           = QAbstractSocket::HostNotFoundError,
        SocketAccessError           = QAbstractSocket::SocketAccessError,
        SocketResourceError         = QAbstractSocket::SocketResourceError,
        SocketTimeoutError          = QAbstractSocket::SocketTimeoutError,
        DatagramTooLargeError       = QAbstractSocket::DatagramTooLargeError,
        NetworkError                = QAbstractSocket::NetworkError,
        AddressInUseError           = QAbstractSocket::AddressInUseError,
        SocketAddressNotAvailableError = QAbstractSocket::SocketAddressNotAvailableError,
        UnsupportedSocketOperationError = QAbstractSocket::UnsupportedSocketOperationError,
        UnknownSocketError          = QAbstractSocket::UnknownSocketError,
        OperationError              = QAbstractSocket::OperationError,
        TemporaryError              = QAbstractSocket::TemporaryError,
    };
    Q_ENUM(SocketError)

    enum NetworkLayerProtocol {
        IPv4Protocol       = QAbstractSocket::IPv4Protocol,
        IPv6Protocol       = QAbstractSocket::IPv6Protocol,
        AnyIPProtocol      = QAbstractSocket::AnyIPProtocol,
        UnknownNetworkLayerProtocol = QAbstractSocket::UnknownNetworkLayerProtocol,
    };
    Q_ENUM(NetworkLayerProtocol)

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
    Q_INVOKABLE bool bindAddress(const QString& address, int port,
                                  int mode = int(QAbstractSocket::DefaultForPlatform));

    Q_INVOKABLE qint64 writeDatagram(const QByteArray& data,
                                      const QString& host, int port);
    Q_INVOKABLE QByteArray readDatagram();

    Q_INVOKABLE bool hasPendingDatagrams() const;
    Q_INVOKABLE qint64 pendingDatagramSize() const;

    Q_INVOKABLE int     state() const       { return QAbstractSocket::state(); }
    Q_INVOKABLE int     error() const       { return QAbstractSocket::error(); }
    Q_INVOKABLE QString errorString() const { return QAbstractSocket::errorString(); }

    Q_INVOKABLE qint64 bytesAvailable() const  { return QIODevice::bytesAvailable(); }
    Q_INVOKABLE QString localAddress() const   { return QAbstractSocket::localAddress().toString(); }
    Q_INVOKABLE int     localPort() const      { return QAbstractSocket::localPort(); }

    Q_INVOKABLE void close() { releaseTracker(); QUdpSocket::close(); }
    Q_INVOKABLE void abort() { releaseTracker(); QAbstractSocket::abort(); }

private:
    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;
    bool m_retained = false;
    GcPin m_gcPin;              // not collectable while retained (see gc-pin.h)
};
