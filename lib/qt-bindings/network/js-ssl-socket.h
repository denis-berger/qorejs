#pragma once

#include <QSslSocket>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration>
#include "gc-pin.h"
#include "js-args.h"

class EventTracker;

// QSslSocket for scripts, the client side; a TLS server is HttpServer.listenTls(). Certificates and
// keys come from PEM files, so that there is no need for wrappers of QSslCertificate and QSslKey.
//
//   var s = new QSslSocket();
//   s.setPeerVerifyMode(QSslSocket.VerifyPeer);
//   s.connectToHostEncrypted("example.com", 443);
//   if (!s.waitForEncrypted(10000)) throw s.errorString();
class JsSslSocket : public QSslSocket {
    Q_OBJECT
    QML_NAMED_ELEMENT(SslSocket)

public:
    // Repeated here: Qt declares it in a namespace, where a class cannot inherit it from. Without
    // TLS 1.0 and 1.1, which Qt 6 has deprecated.
    enum SslProtocol {
        TlsV1_2         = QSsl::TlsV1_2,
        TlsV1_3         = QSsl::TlsV1_3,
        AnyProtocol     = QSsl::AnyProtocol,
        SecureProtocols = QSsl::SecureProtocols,
    };
    Q_ENUM(SslProtocol)

    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsSslSocket();
    ~JsSslSocket() override;

    // --- connection ---
    Q_INVOKABLE void connectToHostEncrypted(const QString& host, int port);
    Q_INVOKABLE void connectToHost(const QString& host, int port);
    Q_INVOKABLE void connectToHost(const QString& host, int port, int openMode);
    Q_INVOKABLE void disconnectFromHost() { QSslSocket::disconnectFromHost(); }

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

    // What the certificate says, empty until the connection is encrypted.
    Q_INVOKABLE QVariantMap peerCertificate() const;
    // [{ error, errorString }]. Not `sslErrors`: that would hide the signal (quirk #13).
    Q_INVOKABLE QVariantList sslErrorsList() const;

    // For a server that asks for the client's certificate. The file may hold a chain, own
    // certificate first; all of it is sent. False when it cannot be read.
    Q_INVOKABLE bool setLocalCertificateFromFile(const QString& path);
    Q_INVOKABLE bool setPrivateKeyFromFile(const QString& path, const QString& algorithm = QStringLiteral("rsa"));

    // --- socket ---
    Q_INVOKABLE int     state() const       { return QAbstractSocket::state(); }
    Q_INVOKABLE int     error() const       { return QAbstractSocket::error(); }
    Q_INVOKABLE QString errorString() const { return QAbstractSocket::errorString(); }

    Q_INVOKABLE qint64 bytesAvailable() const  { return QIODevice::bytesAvailable(); }
    // Encrypted bytes count too: they wait in the socket below, where Qt's
    // bytesToWrite() does not see them.
    Q_INVOKABLE qint64 bytesToWrite() const override {
        return QSslSocket::bytesToWrite() + encryptedBytesToWrite();
    }
    Q_INVOKABLE QString localAddress() const   { return QAbstractSocket::localAddress().toString(); }
    Q_INVOKABLE int     localPort() const      { return QAbstractSocket::localPort(); }
    Q_INVOKABLE QString peerAddress() const    { return QAbstractSocket::peerAddress().toString(); }
    Q_INVOKABLE QString peerName() const       { return QAbstractSocket::peerName(); }
    Q_INVOKABLE int     peerPort() const       { return QAbstractSocket::peerPort(); }
    Q_INVOKABLE bool    isValid() const        { return QAbstractSocket::isValid(); }

    Q_INVOKABLE QByteArray readAll()          { return toScript(QIODevice::readAll()); }
    Q_INVOKABLE QByteArray readLine()         { return toScript(QIODevice::readLine()); }
    Q_INVOKABLE bool       canReadLine() const { return QAbstractSocket::canReadLine(); }
    Q_INVOKABLE qint64     write(const QJSValue& d) { return writeArg(*this, d); }
    Q_INVOKABLE void       close()            { QSslSocket::close(); }
    Q_INVOKABLE bool       atEnd() const      { return QIODevice::atEnd(); }
    Q_INVOKABLE void       abort()            { QAbstractSocket::abort(); }

private:
    void onStateChanged(QAbstractSocket::SocketState state);
    void retainTracker()  { m_alive.begin(this, s_tracker); }
    void releaseTracker() { m_alive.end(this, s_tracker); }

    static thread_local EventTracker* s_tracker;
    KeepAlive m_alive;          // as in JsTcpSocket
};
