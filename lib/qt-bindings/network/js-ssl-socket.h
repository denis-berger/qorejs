#pragma once

#include <QSslSocket>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration>
#include "gc-pin.h"

class EventTracker;

// JS-facing QSslSocket wrapper — raw TLS client/server (Python `ssl`/`socket`,
// Node `tls`). Mirrors js-tcp-socket's tracker lifecycle and the
// QAbstractSocket enum mirrors (quirk #1 — inherited Q_ENUMs don't propagate
// through newQMetaObject), and adds the SSL surface.
//
// Minimal cert/key handling uses FILE-BASED loaders (PEM) rather than exposing
// full QSslCertificate/QSslKey wrapper classes — enough for client-cert auth
// and a TLS server without a second binding surface. peerCertificate() returns
// a plain info map; sslErrors() a list of {error, errorString}.
//
//   var s = new QSslSocket();
//   s.setPeerVerifyMode(QSslSocket.VerifyPeer);
//   s.connectToHostEncrypted("example.com", 443);
//   if (!s.waitForEncrypted(10000)) throw s.errorString();
//   s.write("GET / HTTP/1.0\r\n\r\n");
//   s.waitForReadyRead();
//   s.readAll();
class JsSslSocket : public QSslSocket {
    Q_OBJECT
    QML_NAMED_ELEMENT(SslSocket)

public:
    // --- QAbstractSocket enums (mirrored; same set as JsTcpSocket) ---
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

    // --- QSsl enums (mirrored). TlsV1_0/1_1 omitted (deprecated in Qt6). ---
    enum SslProtocol {
        TlsV1_2         = QSsl::TlsV1_2,
        TlsV1_3         = QSsl::TlsV1_3,
        AnyProtocol     = QSsl::AnyProtocol,
        SecureProtocols = QSsl::SecureProtocols,
    };
    Q_ENUM(SslProtocol)

    enum PeerVerifyMode {
        QueryPeer       = QSslSocket::QueryPeer,
        VerifyNone      = QSslSocket::VerifyNone,
        VerifyPeer      = QSslSocket::VerifyPeer,
        AutoVerifyPeer  = QSslSocket::AutoVerifyPeer,
    };
    Q_ENUM(PeerVerifyMode)

    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsSslSocket();
    ~JsSslSocket() override;

    // --- connection ---
    Q_INVOKABLE void connectToHostEncrypted(const QString& host, int port);
    Q_INVOKABLE void connectToHost(const QString& host, int port);
    Q_INVOKABLE void disconnectFromHost();

    Q_INVOKABLE bool waitForConnected(int msecs = 30000);
    Q_INVOKABLE bool waitForEncrypted(int msecs = 30000);
    Q_INVOKABLE bool waitForReadyRead(int msecs = 30000);
    Q_INVOKABLE bool waitForDisconnected(int msecs = 30000);
    Q_INVOKABLE bool waitForBytesWritten(int msecs = 30000);

    // --- SSL state / config ---
    Q_INVOKABLE bool isEncrypted() const         { return QSslSocket::isEncrypted(); }
    Q_INVOKABLE int  protocol() const            { return static_cast<int>(QSslSocket::protocol()); }
    Q_INVOKABLE void setProtocol(int p)          { QSslSocket::setProtocol(static_cast<QSsl::SslProtocol>(p)); }
    Q_INVOKABLE int  peerVerifyMode() const      { return static_cast<int>(QSslSocket::peerVerifyMode()); }
    Q_INVOKABLE void setPeerVerifyMode(int m)    { QSslSocket::setPeerVerifyMode(static_cast<QSslSocket::PeerVerifyMode>(m)); }
    Q_INVOKABLE void ignoreSslErrors()           { QSslSocket::ignoreSslErrors(); }

    // Peer cert as a plain info map (empty until encrypted). Avoids exposing
    // a QSslCertificate wrapper.
    Q_INVOKABLE QVariantMap peerCertificate() const;
    // Handshake errors as [{error, errorString}, ...]. Named `sslErrorsList`,
    // not `sslErrors` — that would shadow the QSslSocket::sslErrors SIGNAL
    // (quirk #13: same-name Q_INVOKABLE shadows the signal, making it
    // un-connectable from JS).
    Q_INVOKABLE QVariantList sslErrorsList() const;

    // File-based cert/key loaders (PEM) — enough for client-cert auth / server
    // mode without a QSslCertificate/QSslKey wrapper class. Return false on a
    // read/parse failure (no throw).
    Q_INVOKABLE bool setLocalCertificateFromFile(const QString& path);
    Q_INVOKABLE bool setPrivateKeyFromFile(const QString& path, const QString& algorithm = QStringLiteral("rsa"));

    // --- socket plumbing (same re-exposure as JsTcpSocket) ---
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
    Q_INVOKABLE bool    isValid() const        { return QAbstractSocket::isValid(); }

    Q_INVOKABLE QByteArray readAll()          { return QIODevice::readAll(); }
    Q_INVOKABLE QByteArray readLine()         { return QIODevice::readLine(); }
    Q_INVOKABLE qint64     write(const QByteArray& d) { return QIODevice::write(d); }
    Q_INVOKABLE void       close()            { QSslSocket::close(); }
    Q_INVOKABLE bool       atEnd() const      { return QIODevice::atEnd(); }
    Q_INVOKABLE void       abort()            { QAbstractSocket::abort(); }

private slots:
    void onDisconnected();

private:
    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;
    bool m_retained = false;
    GcPin m_gcPin;              // not collectable while retained (see gc-pin.h)
};
