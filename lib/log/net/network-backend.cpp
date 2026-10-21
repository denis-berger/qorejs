#include <qorelog/network-backend.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QSysInfo>
#include <QUrl>

namespace QoreLog {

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

// QtMsgType → RFC 5424 severity number (0..7). DIRECT table — the design doc's
// "logSeverityRank inverse" is loose: rank 0..4 does not map cleanly onto
// syslog 0..7 (Warning is rank 2 but syslog severity 4; Fatal is rank 4 but
// syslog 0). qorejs's `err()` is QtCriticalMsg and levelToken renders it "ERR"
// (above), so QtCriticalMsg → Error=3 — Critical=2 is reserved for a label this
// codebase never emits. Fatal is unreachable from a log call (log-filter.h) but
// mapped to Emergency=0 for correctness.
static int syslogSeverity(QtMsgType t)
{
    switch (t) {
    case QtDebugMsg:    return 7;   // Debug
    case QtInfoMsg:     return 6;   // Informational
    case QtWarningMsg:  return 4;   // Warning
    case QtCriticalMsg: return 3;   // Error (qorejs err() → Critical)
    case QtFatalMsg:    return 0;   // Emergency (unreachable; see log-filter.h)
    default:            return 3;
    }
}

// RFC 5424 facility token → number. Unknown token → warn + local0 (16) so the
// wire stays parseable for a misconfigured collector. Case-insensitive.
static int facilityCode(const QString& token)
{
    static const QHash<QString, int> kFacilities = {
        {QStringLiteral("kern"), 0},     {QStringLiteral("user"), 1},
        {QStringLiteral("mail"), 2},     {QStringLiteral("daemon"), 3},
        {QStringLiteral("auth"), 4},     {QStringLiteral("syslog"), 5},
        {QStringLiteral("lpr"), 6},      {QStringLiteral("news"), 7},
        {QStringLiteral("uucp"), 8},     {QStringLiteral("cron"), 9},
        {QStringLiteral("authpriv"), 10},{QStringLiteral("ftp"), 11},
        {QStringLiteral("ntp"), 12},     {QStringLiteral("audit"), 13},
        {QStringLiteral("alert"), 14},   {QStringLiteral("clock"), 15},
        {QStringLiteral("local0"), 16},  {QStringLiteral("local1"), 17},
        {QStringLiteral("local2"), 18},  {QStringLiteral("local3"), 19},
        {QStringLiteral("local4"), 20},  {QStringLiteral("local5"), 21},
        {QStringLiteral("local6"), 22},  {QStringLiteral("local7"), 23},
    };
    auto it = kFacilities.constFind(token.toLower());
    if (it != kFacilities.constEnd())
        return it.value();
    qWarning("NetworkBackend: unknown syslog facility '%s', falling back to local0 (16)",
             qPrintable(token));
    return 16;
}

// RFC 5424 §6.3.3 SD-PARAM VALUE escape: `"` `\` `]` MUST be backslash-escaped
// inside the quoted value. An unescaped `]` would close the SD-ELEMENT early
// and corrupt the frame. SD-ID/PARAM-NAME are fixed literals (no escaping).
static QString escapeSdParam(const QString& s)
{
    QString out;
    out.reserve(s.size() + 4);
    for (QChar c : s) {
        if (c == u'"' || c == u'\\' || c == u']')
            out.append(u'\\');
        out.append(c);
    }
    return out;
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

    if (m_format.compare(QLatin1String("syslog"), Qt::CaseInsensitive) == 0) {
        // RFC 5424: <PRI>VERSION TIMESTAMP HOSTNAME APP-NAME PROCID MSGID SD MSG.
        // PRI = facility·8 + severity. The `line`/`json` formatters surface
        // category prominently; RFC 5424 has no native category field, so it
        // rides in STRUCTURED-DATA. HOSTNAME/APP-NAME/PROCID are derived (lean
        // API — no speculative tag-override props). MSGID is the fixed nilvalue.
        const int pri = facilityCode(m_facility) * 8 + syslogSeverity(r.type);

        QString host = QSysInfo::machineHostName();
        if (host.isEmpty())
            host = QStringLiteral("localhost");
        QString app = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
        if (app.isEmpty())
            app = QStringLiteral("qorejs");
        const QString procid = QString::number(QCoreApplication::applicationPid());

        // UTC with millisecond time-frac + 'Z'. (The `line` path formats local
        // time for humans; a machine collector wants UTC. 'T'/'Z' are literals.)
        const QString ts = QDateTime::fromMSecsSinceEpoch(r.timestampMs).toUTC()
                               .toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzz"))
                         + u'Z';

        QString sd = QStringLiteral("-");   // nilvalue when category is empty
        if (!r.category.isEmpty())
            sd = QStringLiteral("[meta category=\"%1\"]").arg(escapeSdParam(r.category));

        // RFC 5424 MSG must not break TCP newline framing; collapse CR/LF to a
        // space unconditionally (UDP tolerates LFs in a datagram, but keeping
        // the formatter transport-agnostic avoids the only m_transport branch
        // here). The json formatter escapes `\n` inside the JSON string, so
        // json is unaffected. RFC 6587 octet-counting (deferred, plan §7.1)
        // would lift this. (The `line` format has the same latent issue and is
        // NOT changed here — keep this slice narrow.)
        QString msg = r.msg;
        msg.replace(u'\n', u' ');
        msg.replace(u'\r', u' ');

        // %5 is PROCID; the literal "-" after it is MSGID (nilvalue).
        QString line = QStringLiteral("<%1>1 %2 %3 %4 %5 - %6 %7\n")
                           .arg(pri).arg(ts, host, app, procid, sd, msg);
        return line.toUtf8();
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

} // namespace QoreLog
