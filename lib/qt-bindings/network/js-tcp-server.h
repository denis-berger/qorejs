#pragma once

#include <QTcpServer>
#include <QtQmlIntegration>
#include "accept-guard.h"
#include "gc-pin.h"

class EventTracker;
class JsTcpSocket;

// QTcpServer for scripts. It keeps the process while it listens. Its connections are JsTcpSockets;
// one that nextPendingConnection() handed out is the script's, keeps the process itself and outlives
// the server.
class JsTcpServer : public QTcpServer {
    Q_OBJECT
    QML_NAMED_ELEMENT(TcpServer)

public:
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

    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsTcpServer();
    ~JsTcpServer() override;

    Q_INVOKABLE bool listen(const QString& host, int port);
    Q_INVOKABLE void close();
    Q_INVOKABLE bool isListening() const;
    Q_INVOKABLE int  serverPort() const;
    Q_INVOKABLE QString serverAddress() const;
    Q_INVOKABLE bool hasPendingConnections() const;
    Q_INVOKABLE int  maxPendingConnections() const;
    Q_INVOKABLE void setMaxPendingConnections(int n);
    Q_INVOKABLE QTcpSocket* nextPendingConnection() override;

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private:
    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;
    bool m_retained = false;
    AcceptGuard m_guard { this };
    GcPin m_gcPin;              // not collectable while retained
};
