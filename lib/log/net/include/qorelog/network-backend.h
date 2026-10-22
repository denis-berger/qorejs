#pragma once

#include <QAbstractSocket>
#include <QList>
#include <QString>

#include <qorelog/log-backend.h>

class QTcpServer;
class QTcpSocket;

namespace QoreLog {

// Sends records over a socket; never receives records. Configure via
// properties (the same names in QML `Log.Net` and qorejs `qore:lognet`):
//   auto* nb = new NetworkBackend; nb->setProperty("port", 5140);
//   LogCore::instance()->addBackend(nb);
//
// mode "connect" (default): dial host:port, TCP or UDP.
// mode "listen": TCP only; accept clients and send every record to each.
//   Records with no client connected are dropped. A client may narrow its
//   feed with a JSON line, e.g. {"default":"off","filters":{"net":"inf"}},
//   applied after this backend's own filter. Clients can't inject records.
class NetworkBackend : public LogBackend {
    Q_OBJECT

    // Read on first record (or start()), so set them right after construction.
    Q_PROPERTY(QString host MEMBER m_host)
    Q_PROPERTY(int port MEMBER m_port)
    Q_PROPERTY(QString format MEMBER m_format)        // "line" | "json" (JSONL) | "syslog" (RFC 5424)
    Q_PROPERTY(QString facility MEMBER m_facility)    // syslog only; default "local0"
    Q_PROPERTY(QString transport MEMBER m_transport)  // "tcp" | "udp"
    Q_PROPERTY(QString mode MEMBER m_mode)            // "connect" | "listen"

public:
    Q_INVOKABLE explicit NetworkBackend(QObject* parent = nullptr);

    bool deferred() const override { return true; }   // sockets: main thread only

    // Connect/bind now instead of on the first record (listen mode: lets
    // clients attach before anything is logged). Idempotent.
    Q_INVOKABLE void start();

    void emitRecord(const LogRecord& r) override;

private:
    struct ClientConn {
        QTcpSocket* sock = nullptr;
        QByteArray inbuf;
        LogFilter filter;
        bool hasFilter = false;   // no control line yet → everything
    };

    bool isListen() const;
    void ensureTransport();
    void ensureSocket();
    void ensureServer();
    void onClientData(ClientConn* cc);
    QByteArray serialize(const LogRecord& r) const;

    QString m_host;
    int m_port = 0;
    QString m_format = QStringLiteral("line");
    QString m_facility = QStringLiteral("local0");
    QString m_transport = QStringLiteral("tcp");
    QString m_mode = QStringLiteral("connect");

    QAbstractSocket* m_socket = nullptr;
    QTcpServer* m_server = nullptr;
    QList<ClientConn*> m_clients;
};

} // namespace QoreLog
