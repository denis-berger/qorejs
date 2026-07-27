#pragma once

#include <QTcpSocket>
#include <QtQmlIntegration>
#include "gc-pin.h"

class EventTracker;

// JS-facing QTcpSocket wrapper. Retains the auto-quit tracker while
// connected so scripts using .connect() or signalToPromise on socket
// signals don't auto-quit prematurely.
//
// QAbstractSocket enums are mirrored here — inherited Q_ENUMs don't
// propagate through newQMetaObject().
class JsTcpSocket : public QTcpSocket {
    Q_OBJECT
    QML_NAMED_ELEMENT(TcpSocket)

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
        ProxyAuthenticationRequiredError = QAbstractSocket::ProxyAuthenticationRequiredError,
        SslHandshakeFailedError     = QAbstractSocket::SslHandshakeFailedError,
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

    Q_INVOKABLE JsTcpSocket();
    ~JsTcpSocket() override;

    Q_INVOKABLE void connectToHost(const QString& host, int port);
    Q_INVOKABLE void connectToHost(const QString& host, int port, int openMode);
    Q_INVOKABLE void disconnectFromHost();

    Q_INVOKABLE bool waitForConnected(int msecs = 30000);
    Q_INVOKABLE bool waitForReadyRead(int msecs = 30000);
    Q_INVOKABLE bool waitForDisconnected(int msecs = 30000);
    Q_INVOKABLE bool waitForBytesWritten(int msecs = 30000);

    Q_INVOKABLE int     state() const       { return QAbstractSocket::state(); }
    Q_INVOKABLE int     error() const       { return QAbstractSocket::error(); }
    Q_INVOKABLE QString errorString() const { return QAbstractSocket::errorString(); }

    Q_INVOKABLE qint64 bytesAvailable() const  { return QIODevice::bytesAvailable(); }
    Q_INVOKABLE qint64 bytesToWrite() const    { return QAbstractSocket::bytesToWrite(); }

    Q_INVOKABLE QString localAddress() const   { return QAbstractSocket::localAddress().toString(); }
    Q_INVOKABLE int     localPort() const      { return QAbstractSocket::localPort(); }
    Q_INVOKABLE QString peerAddress() const    { return QAbstractSocket::peerAddress().toString(); }
    Q_INVOKABLE QString peerName() const       { return QAbstractSocket::peerName(); }
    Q_INVOKABLE int     peerPort() const       { return QAbstractSocket::peerPort(); }

    Q_INVOKABLE bool isValid() const           { return QAbstractSocket::isValid(); }
    Q_INVOKABLE qintptr socketDescriptor() const  { return QAbstractSocket::socketDescriptor(); }

    Q_INVOKABLE void setSocketOption(int option, const QVariant& value) {
        QAbstractSocket::setSocketOption(QAbstractSocket::SocketOption(option), value);
    }
    Q_INVOKABLE QVariant socketOption(int option) {
        return QAbstractSocket::socketOption(QAbstractSocket::SocketOption(option));
    }

    Q_INVOKABLE void abort() { QAbstractSocket::abort(); }

    // QIODevice methods re-exposed as Q_INVOKABLE — V4 can't call plain
    // public methods, only Q_INVOKABLE, slots, and properties.
    Q_INVOKABLE QByteArray readAll()          { return QIODevice::readAll(); }
    Q_INVOKABLE QByteArray readLine()         { return QIODevice::readLine(); }
    Q_INVOKABLE qint64     write(const QByteArray& d) { return QIODevice::write(d); }
    Q_INVOKABLE void       close()            { QTcpSocket::close(); }
    Q_INVOKABLE bool       atEnd() const      { return QIODevice::atEnd(); }

private slots:
    void onDisconnected();

private:
    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;
    bool m_retained = false;
    GcPin m_gcPin;              // not collectable while retained (see gc-pin.h)
};
