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

static QString basenameOf(const QString& file)
{
    QString f = file;
    if (f.startsWith(u"file:"))
        f = QUrl(f).path();
    return QFileInfo(f).fileName();
}

// RFC 5424 severity. QtCriticalMsg is our "ERR", so Error (3), not Critical (2).
static int syslogSeverity(QtMsgType t)
{
    switch (t) {
    case QtDebugMsg:    return 7;   // Debug
    case QtInfoMsg:     return 6;   // Informational
    case QtWarningMsg:  return 4;   // Warning
    case QtCriticalMsg: return 3;   // Error
    case QtFatalMsg:    return 0;   // Emergency
    default:            return 3;
    }
}

// Unknown → warn, local0.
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

// RFC 5424 §6.3.3: escape `"` `\` `]` in a PARAM-VALUE.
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
        return;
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
            QObject::connect(c, &QTcpSocket::readyRead, this, [this, cc] {
                onClientData(cc);
            });
            QObject::connect(c, &QTcpSocket::disconnected, this, [this, cc] {
                m_clients.removeAll(cc);
                cc->sock->deleteLater();
                delete cc;
            });
        }
    });
    const QHostAddress addr = m_host.isEmpty() ? QHostAddress(QHostAddress::Any)
                                               : QHostAddress(m_host);
    if (!m_server->listen(addr, static_cast<quint16>(m_port)))
        qWarning("NetworkBackend: listen on %s:%d failed: %s",
                 qPrintable(m_host.isEmpty() ? QStringLiteral("*") : m_host),
                 m_port, qPrintable(m_server->errorString()));
}

// Each JSON line replaces the client's filter; anything else is ignored.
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
            continue;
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
        // <PRI>1 TIMESTAMP HOSTNAME APP-NAME PROCID MSGID SD MSG; the
        // category goes in STRUCTURED-DATA.
        const int pri = facilityCode(m_facility) * 8 + syslogSeverity(r.type);

        QString host = QSysInfo::machineHostName();
        if (host.isEmpty())
            host = QStringLiteral("localhost");
        QString app = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
        if (app.isEmpty())
            app = QStringLiteral("qorejs");
        const QString procid = QString::number(QCoreApplication::applicationPid());

        const QString ts = QDateTime::fromMSecsSinceEpoch(r.timestampMs).toUTC()
                               .toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzz"))
                         + u'Z';

        QString sd = QStringLiteral("-");
        if (!r.category.isEmpty())
            sd = QStringLiteral("[meta category=\"%1\"]").arg(escapeSdParam(r.category));

        // Newlines would break TCP framing (no RFC 6587 octet counting).
        // TODO: the `line` format has the same problem.
        QString msg = r.msg;
        msg.replace(u'\n', u' ');
        msg.replace(u'\r', u' ');

        // "-" after PROCID is MSGID.
        QString line = QStringLiteral("<%1>1 %2 %3 %4 %5 - %6 %7\n")
                           .arg(pri).arg(ts, host, app, procid, sd, msg);
        return line.toUtf8();
    }

    // "line": same as FileBackend.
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
    if (m_port <= 0)
        return;

    const QByteArray bytes = serialize(r);

    if (isListen()) {
        ensureServer();
        for (ClientConn* cc : std::as_const(m_clients)) {
            if (cc->hasFilter && !cc->filter.accepts(r))
                continue;
            cc->sock->write(bytes);
        }
        return;
    }

    if (m_host.isEmpty())
        return;
    ensureSocket();
    // (Re)dial lazily; writes made while connecting are buffered by Qt.
    if (m_socket->state() == QAbstractSocket::UnconnectedState)
        m_socket->connectToHost(m_host, static_cast<quint16>(m_port));
    m_socket->write(bytes);
}

} // namespace QoreLog
