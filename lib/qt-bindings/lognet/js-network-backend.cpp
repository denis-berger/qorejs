#include "js-network-backend.h"

#include <QDateTime>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QUrl>

// Uppercase level token (Zephyr-style — what you READ is uppercase even though
// the Logger methods are camelCase). Kept file-local, mirroring FileBackend's
// own copy so the backends stay independently readable.
static QString levelToken(QtMsgType t)
{
    switch (t) {
    case QtDebugMsg:    return QStringLiteral("DBG");
    case QtInfoMsg:     return QStringLiteral("INF");
    case QtWarningMsg:  return QStringLiteral("WRN");
    case QtCriticalMsg: return QStringLiteral("ERR");
    default:            return QStringLiteral("ERR");
    }
}

// Strip a record's source path to a basename (records from QML/C++ carry a
// file:// URL or path; JS-mode logger records carry none — quirk #35).
static QString basenameOf(const QString& file)
{
    QString f = file;
    if (f.startsWith(u"file:"))
        f = QUrl(f).path();
    return QFileInfo(f).fileName();
}

NetworkBackend::NetworkBackend(QObject* parent)
    : LogBackend(parent)
{
}

bool NetworkBackend::isListen() const
{
    return m_mode.compare(QLatin1String("listen"), Qt::CaseInsensitive) == 0;
}

void NetworkBackend::start()
{
    if (m_host.isEmpty() && !isListen())
        return;   // connect mode needs a target; listen binds on any/host
    if (m_port <= 0)
        return;
    ensureTransport();
}

void NetworkBackend::ensureTransport()
{
    if (isListen())
        ensureServer();
    else
        ensureSocket();
}

void NetworkBackend::ensureSocket()
{
    if (m_socket)
        return;
    if (m_transport.compare(QLatin1String("udp"), Qt::CaseInsensitive) == 0)
        m_socket = new QUdpSocket(this);
    else
        m_socket = new QTcpSocket(this);
}

void NetworkBackend::ensureServer()
{
    if (m_server)
        return;
    if (m_transport.compare(QLatin1String("udp"), Qt::CaseInsensitive) == 0) {
        qWarning("NetworkBackend: mode=listen requires transport=tcp "
                 "(udp has no listen); ignoring");
        return;
    }
    m_server = new QTcpServer(this);
    QObject::connect(m_server, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket* c = m_server->nextPendingConnection()) {
            auto* cc = new ClientConn;
            cc->sock = c;
            m_clients.append(cc);
            // Inbound bytes are filter-control lines (never log data).
            QObject::connect(c, &QTcpSocket::readyRead, this, [this, cc] {
                onClientData(cc);
            });
            // Drop the client from the broadcast list when it disconnects.
            QObject::connect(c, &QTcpSocket::disconnected, this, [this, cc] {
                m_clients.removeAll(cc);
                cc->sock->deleteLater();
                delete cc;
            });
        }
    });
    // Bind. An empty host listens on all interfaces (QHostAddress::Any).
    const QHostAddress addr = m_host.isEmpty() ? QHostAddress(QHostAddress::Any)
                                               : QHostAddress(m_host);
    if (!m_server->listen(addr, static_cast<quint16>(m_port)))
        qWarning("NetworkBackend: listen on %s:%d failed: %s",
                 qPrintable(m_host.isEmpty() ? QStringLiteral("*") : m_host),
                 m_port, qPrintable(m_server->errorString()));
}

// A client sent bytes: buffer them and parse each complete newline-framed line
// as a JSON filter-control message. A message REPLACES the connection's filter
// (the client sends its full desired spec each time). Malformed lines and
// non-object JSON are ignored — the grammar is a bounded filter spec, so a
// client can only narrow its own subscription, never inject a record.
void NetworkBackend::onClientData(ClientConn* cc)
{
    cc->inbuf += cc->sock->readAll();
    int nl;
    while ((nl = cc->inbuf.indexOf('\n')) >= 0) {
        const QByteArray line = cc->inbuf.left(nl).trimmed();
        cc->inbuf.remove(0, nl + 1);
        if (line.isEmpty())
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(line);
        if (!doc.isObject())
            continue;   // ignore malformed / non-object control lines
        const QJsonObject o = doc.object();

        LogFilter f;
        if (o.value(QStringLiteral("default")).isString())
            f.setDefaultLevel(o.value(QStringLiteral("default")).toString());
        const QJsonValue filters = o.value(QStringLiteral("filters"));
        if (filters.isObject()) {
            const QJsonObject fo = filters.toObject();
            for (auto it = fo.constBegin(); it != fo.constEnd(); ++it)
                if (it.value().isString())
                    f.setFilter(it.key(), it.value().toString());
        }
        cc->filter = f;
        cc->hasFilter = true;
    }
}

QByteArray NetworkBackend::serialize(const LogRecord& r) const
{
    if (m_format.compare(QLatin1String("json"), Qt::CaseInsensitive) == 0) {
        // JSONL: one compact object per line. `loc` present only when the
        // record carries a source location.
        QJsonObject o;
        o.insert(QStringLiteral("ts"), r.timestampMs);
        o.insert(QStringLiteral("level"), levelToken(r.type));
        o.insert(QStringLiteral("cat"), r.category);
        o.insert(QStringLiteral("msg"), r.msg);
        if (r.line > 0 && !r.file.isEmpty())
            o.insert(QStringLiteral("loc"),
                     QStringLiteral("%1:%2").arg(basenameOf(r.file)).arg(r.line));
        QByteArray line = QJsonDocument(o).toJson(QJsonDocument::Compact);
        line += '\n';
        return line;
    }

    // "line": the FileBackend decorated line.
    const QString t = QDateTime::fromMSecsSinceEpoch(r.timestampMs)
                          .time().toString(QStringLiteral("HH:mm:ss.zzz"));
    QString line = QStringLiteral("[%1] [%2] [%3] %4")
                       .arg(t, levelToken(r.type), r.category, r.msg);
    if (r.line > 0 && !r.file.isEmpty())
        line += QStringLiteral("  @ %1:%2").arg(basenameOf(r.file)).arg(r.line);
    line += u'\n';
    return line.toUtf8();
}

void NetworkBackend::emitRecord(const LogRecord& r)
{
    // Runs on the main thread (deferred backend). Without a port there is
    // nowhere to send — drop silently (mirrors FileBackend dropping when the
    // file failed to open). connect mode also needs a host.
    if (m_port <= 0)
        return;

    const QByteArray bytes = serialize(r);

    if (isListen()) {
        ensureServer();
        // Broadcast to every connected client, gated by that client's own
        // subscription filter (the static per-backend filter already passed via
        // LogCore). A client that never sent a control line gets everything. No
        // client → the record goes nowhere (the ring still holds history).
        for (ClientConn* cc : std::as_const(m_clients)) {
            if (cc->hasFilter && !cc->filter.accepts(r))
                continue;
            cc->sock->write(bytes);
        }
        return;
    }

    // connect mode.
    if (m_host.isEmpty())
        return;
    ensureSocket();
    // Dial (or re-dial after a drop) lazily. QAbstractSocket buffers writes made
    // while connecting and flushes them once connected, so records emitted
    // before the handshake completes are not lost. A late connect failure is
    // retried on the next record.
    if (m_socket->state() == QAbstractSocket::UnconnectedState)
        m_socket->connectToHost(m_host, static_cast<quint16>(m_port));
    m_socket->write(bytes);
}
