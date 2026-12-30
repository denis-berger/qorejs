#pragma once

#include <QAbstractSocket>
#include <QElapsedTimer>
#include <QList>
#include <QQueue>
#include <QString>
#include <QTimer>

#include <qorelog/log-backend.h>

class QTcpServer;
class QTcpSocket;

namespace QoreLog {

// Sends records to a collector, or to clients that connect (docs/qorejs/14-logging.md, "Network sink").
//   auto* nb = new NetworkBackend; nb->setProperty("port", 5140);
//   LogCore::instance()->addBackend(nb);
//
// "connect": while the collector is not there up to 1 MB of records wait, then the oldest are lost, and
// it is told how many. Dialled again after 1 s, later up to 30 s.
// "listen": tcp only. A client gets every record, or what is left of them by its own filter, a line of
// JSON that counts after the filter of this backend. At most 32 clients; one that does not read, or
// sends a line of more than 64 KB, is dropped.
class NetworkBackend : public LogBackend {
    Q_OBJECT

    // Read with the first record or start(), so set them right after construction.
    Q_PROPERTY(QString host MEMBER m_host)
    Q_PROPERTY(int port MEMBER m_port)
    Q_PROPERTY(QString format MEMBER m_format)        // "line" | "json" (JSONL) | "syslog" (RFC 5424)
    Q_PROPERTY(QString facility MEMBER m_facility)    // syslog only; default, and for an unknown one, "local0"
    Q_PROPERTY(QString transport MEMBER m_transport)  // "tcp" | "udp"
    Q_PROPERTY(QString mode MEMBER m_mode)            // "connect" | "listen"

public:
    Q_INVOKABLE explicit NetworkBackend(QObject* parent = nullptr);
    ~NetworkBackend() override;

    bool deferred() const override { return true; }   // sockets: main thread only

    // Connects or listens now instead of with the first record, so that clients can come before that.
    // May be called again.
    Q_INVOKABLE void start();

    void emitRecord(const LogRecord& r) override;
    void finish(const QDeadlineTimer& deadline) override;
    QString problem() const override;

private:
    struct ClientConn {
        QTcpSocket* sock = nullptr;
        QByteArray inbuf;
        LogFilter filter;
        bool hasFilter = false;   // no control line yet → everything
    };

    bool isListen() const;
    bool isUdp() const;
    bool isJson() const;
    bool isSyslog() const;
    bool ensureTransport();
    bool ensureSocket();
    bool ensureServer();
    void addClient(QTcpSocket* sock);
    void dropClient(QTcpSocket* sock, const QString& why);
    void onClientData(ClientConn* cc);
    void sendToClients(const LogRecord& r, const QByteArray& bytes);
    void enqueue(const QByteArray& bytes);
    void dial();
    void onConnected();
    void onError();
    void pump();
    void reportDown(const QString& why);
    QString address() const;
    QByteArray serialize(const LogRecord& r) const;

    QString m_host;
    int m_port = 0;
    QString m_format = QStringLiteral("line");
    QString m_facility = QStringLiteral("local0");
    QString m_transport = QStringLiteral("tcp");
    QString m_mode = QStringLiteral("connect");

    // connect mode
    QAbstractSocket* m_socket = nullptr;
    QQueue<QByteArray> m_queue;      // one entry per record
    qsizetype m_queuedBytes = 0;
    qint64 m_lost = 0;               // dropped from the queue, the collector does not know yet
    static constexpr int kFirstRedialMs = 1000;
    int m_redialMs = kFirstRedialMs;
    QTimer m_redial;

    // listen mode
    QTcpServer* m_server = nullptr;
    QList<ClientConn*> m_clients;
    bool m_dropReported = false;

    bool m_problemReported = false;
    bool m_down = false;             // the last attempt to connect or listen failed
    QElapsedTimer m_downReported;
};

} // namespace QoreLog
