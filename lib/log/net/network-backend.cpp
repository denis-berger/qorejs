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
#include <QTimer>
#include <QUrl>

#include <sys/resource.h>
#include <unistd.h>

#include <utility>

namespace QoreLog {

namespace {

// How much waits for a peer that does not take it. A burst of 4096 records has to fit.
constexpr qsizetype kMaxWaiting = 1024 * 1024;
// What the socket has is lost with the connection, so it gets little at a time.
constexpr qsizetype kMaxInSocket = 64 * 1024;
constexpr qsizetype kMaxClientLine = 64 * 1024;
constexpr int kMaxClients = 32;
constexpr int kLastRedialMs = 30000;
constexpr int kReportEveryMs = 60000;

// Qt does not notice when accept() finds no free file: the event loop spins, with a whole
// CPU core. So a client that would take one of the last files is closed, and the server
// rests until there are more. (qorejs has the same in lib/qore-core/accept-guard.h, which
// this library cannot use.)
class LogServer : public QTcpServer {
public:
    using QTcpServer::QTcpServer;

protected:
    void incomingConnection(qintptr descriptor) override
    {
        if (!isScarce(descriptor)) {
            QTcpServer::incomingConnection(descriptor);
            return;
        }
        ::close(int(descriptor));
        pauseAccepting();
        rest();
    }

private:
    // A new file always gets the lowest free number.
    static bool isScarce(qintptr descriptor)
    {
        rlimit limit;
        if (getrlimit(RLIMIT_NOFILE, &limit) != 0 || limit.rlim_cur == RLIM_INFINITY)
            return false;
        return rlim_t(descriptor) >= limit.rlim_cur - qMin<rlim_t>(16, limit.rlim_cur / 4);
    }

    void rest()
    {
        QTimer::singleShot(1000, this, [this] {
            const int probe = ::dup(int(socketDescriptor()));
            if (probe >= 0)
                ::close(probe);
            if (probe < 0 || isScarce(probe))
                rest();
            else
                resumeAccepting();
        });
    }
};

} // namespace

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

// -1 = unknown.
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
    return kFacilities.value(token.toLower(), -1);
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
    m_redial.setSingleShot(true);
    connect(&m_redial, &QTimer::timeout, this, &NetworkBackend::dial);
}

NetworkBackend::~NetworkBackend()
{
    qDeleteAll(m_clients);
}

static bool isWord(const QString& value, const char* word)
{
    return value.compare(QLatin1String(word), Qt::CaseInsensitive) == 0;
}

bool NetworkBackend::isListen() const { return isWord(m_mode, "listen"); }
bool NetworkBackend::isUdp() const    { return isWord(m_transport, "udp"); }
bool NetworkBackend::isJson() const   { return isWord(m_format, "json"); }
bool NetworkBackend::isSyslog() const { return isWord(m_format, "syslog"); }

QString NetworkBackend::problem() const
{
    if (!isListen() && !isWord(m_mode, "connect"))
        return QStringLiteral("unknown mode '%1' (connect or listen)").arg(m_mode);
    if (!isUdp() && !isWord(m_transport, "tcp"))
        return QStringLiteral("unknown transport '%1' (tcp or udp)").arg(m_transport);
    if (!isJson() && !isSyslog() && !isWord(m_format, "line"))
        return QStringLiteral("unknown format '%1' (line, json or syslog)").arg(m_format);
    if (m_port < 0 || m_port > 65535)      // 0: not set yet
        return QStringLiteral("port %1 is not in 1..65535").arg(m_port);
    if (isListen() && isUdp())
        return QStringLiteral("mode listen needs transport tcp");
    if (isListen() && !m_host.isEmpty() && QHostAddress(m_host).isNull())
        return QStringLiteral("mode listen needs an IP address as host, not '%1'").arg(m_host);
    return {};
}

void NetworkBackend::start()
{
    const QString wrong = problem();
    if (!wrong.isEmpty()) {
        LogCore::misuse(this, QStringLiteral("NetworkBackend: ") + wrong);
        return;
    }
    if (ensureTransport() && m_socket && m_socket->state() == QAbstractSocket::UnconnectedState
        && !m_redial.isActive())
        dial();
}

bool NetworkBackend::ensureTransport()
{
    if (m_socket || m_server)
        return true;
    if (m_port == 0 || (m_host.isEmpty() && !isListen()))
        return false;
    const QString wrong = problem();
    if (!wrong.isEmpty()) {
        if (!std::exchange(m_problemReported, true))
            report(QStringLiteral("NetworkBackend: ") + wrong);
        return false;
    }
    if (isSyslog() && facilityCode(m_facility) < 0 && !std::exchange(m_problemReported, true))
        report(QStringLiteral("NetworkBackend: unknown syslog facility '%1', using local0")
                   .arg(m_facility));
    return isListen() ? ensureServer() : ensureSocket();
}

QString NetworkBackend::address() const
{
    return QStringLiteral("%1:%2").arg(m_host.isEmpty() ? QStringLiteral("*") : m_host).arg(m_port);
}

void NetworkBackend::reportDown(const QString& why)
{
    // Not for each attempt, and not for each connection of a collector that takes and
    // closes them.
    if (std::exchange(m_down, true)
        || (m_downReported.isValid() && !m_downReported.hasExpired(kReportEveryMs)))
        return;
    m_downReported.start();
    report(QStringLiteral("NetworkBackend: %1 %2: %3")
               .arg(isListen() ? QStringLiteral("cannot listen on") : QStringLiteral("no connection to"),
                    address(), why));
}

// ---------------------------------------------------------------- connect mode

bool NetworkBackend::ensureSocket()
{
    if (isUdp())
        m_socket = new QUdpSocket(this);
    else
        m_socket = new QTcpSocket(this);
    connect(m_socket, &QAbstractSocket::connected, this, &NetworkBackend::onConnected);
    connect(m_socket, &QAbstractSocket::errorOccurred, this, &NetworkBackend::onError);
    connect(m_socket, &QAbstractSocket::bytesWritten, this, &NetworkBackend::pump);
    // What a collector says is not wanted, but it must not pile up.
    connect(m_socket, &QAbstractSocket::readyRead, m_socket, [s = m_socket] { s->readAll(); });
    return true;
}

void NetworkBackend::dial()
{
    m_redial.stop();
    m_socket->connectToHost(m_host, static_cast<quint16>(m_port));
}

void NetworkBackend::onConnected()
{
    m_down = false;
    m_redialMs = kFirstRedialMs;
    if (m_lost > 0) {
        LogRecord note;
        note.type = QtWarningMsg;
        note.category = QStringLiteral("log");
        note.msg = QStringLiteral("%1 records lost while there was no connection")
                       .arg(std::exchange(m_lost, 0));
        note.timestampMs = QDateTime::currentMSecsSinceEpoch();
        const QByteArray bytes = serialize(note);
        m_queue.prepend(bytes);
        m_queuedBytes += bytes.size();
    }
    pump();
}

void NetworkBackend::onError()
{
    reportDown(m_socket->errorString());
    // Not at once: the socket is still busy with the end of this connection. One for udp
    // stays connected.
    if (!m_queue.isEmpty() && !m_redial.isActive()
        && m_socket->state() != QAbstractSocket::ConnectedState) {
        m_redial.start(m_redialMs);
        m_redialMs = qMin(m_redialMs * 2, kLastRedialMs);
    }
}

void NetworkBackend::enqueue(const QByteArray& bytes)
{
    m_queue.enqueue(bytes);
    m_queuedBytes += bytes.size();
    while (m_queuedBytes > kMaxWaiting && m_queue.size() > 1) {
        m_queuedBytes -= m_queue.dequeue().size();
        ++m_lost;
    }
}

void NetworkBackend::pump()
{
    // Before it is connected a socket for udp takes nothing.
    while (!m_queue.isEmpty() && m_socket->state() == QAbstractSocket::ConnectedState
           && m_socket->bytesToWrite() < kMaxInSocket) {
        const QByteArray bytes = m_queue.dequeue();
        m_queuedBytes -= bytes.size();
        m_socket->write(bytes);
    }
}

// ----------------------------------------------------------------- listen mode

bool NetworkBackend::ensureServer()
{
    auto* server = new LogServer(this);
    const QHostAddress addr = m_host.isEmpty() ? QHostAddress(QHostAddress::Any)
                                               : QHostAddress(m_host);
    if (!server->listen(addr, static_cast<quint16>(m_port))) {
        reportDown(server->errorString());
        delete server;                       // again with the next record
        return false;
    }
    m_down = false;
    m_server = server;
    connect(m_server, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket* c = m_server->nextPendingConnection())
            addClient(c);
    });
    return true;
}

void NetworkBackend::addClient(QTcpSocket* sock)
{
    auto* cc = new ClientConn;
    cc->sock = sock;
    m_clients.append(cc);
    sock->setReadBufferSize(kMaxClientLine);
    connect(sock, &QTcpSocket::readyRead, this, [this, cc] { onClientData(cc); });
    connect(sock, &QTcpSocket::disconnected, this, [this, cc] {
        m_clients.removeAll(cc);
        cc->sock->deleteLater();
        delete cc;
    });
    if (m_clients.size() > kMaxClients)
        dropClient(sock, QStringLiteral("more than %1 clients").arg(kMaxClients));
}

void NetworkBackend::dropClient(QTcpSocket* sock, const QString& why)
{
    const QString peer = sock->peerAddress().toString();
    sock->abort();                           // to disconnected(), which forgets it
    // Once: a peer that wants to could go on like that.
    if (!std::exchange(m_dropReported, true))
        report(QStringLiteral("NetworkBackend: dropped client %1: %2").arg(peer, why));
}

void NetworkBackend::sendToClients(const LogRecord& r, const QByteArray& bytes)
{
    QList<QTcpSocket*> full;
    for (ClientConn* cc : std::as_const(m_clients)) {
        if (cc->hasFilter && !cc->filter.accepts(r))
            continue;
        cc->sock->write(bytes);
        if (cc->sock->bytesToWrite() > kMaxWaiting)
            full.append(cc->sock);
    }
    // Not in the loop above: both may end the connection, and that changes m_clients. The
    // socket is there until the event loop runs.
    for (QTcpSocket* sock : std::as_const(full)) {
        sock->flush();       // the kernel may take it, the event loop did not come to it yet
        if (sock->bytesToWrite() > kMaxWaiting)
            dropClient(sock, QStringLiteral("it does not read"));
    }
}

// Each JSON line replaces the client's filter; anything else is ignored.
void NetworkBackend::onClientData(ClientConn* cc)
{
    // Only what is new can have the end of the line.
    qsizetype from = cc->inbuf.size();
    cc->inbuf += cc->sock->readAll();
    qsizetype begin = 0;
    for (qsizetype nl; (nl = cc->inbuf.indexOf('\n', from)) >= 0; from = begin) {
        const QByteArray line = cc->inbuf.mid(begin, nl - begin).trimmed();
        begin = nl + 1;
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
    cc->inbuf.remove(0, begin);
    if (cc->inbuf.size() > kMaxClientLine)
        dropClient(cc->sock, QStringLiteral("a line of more than %1 bytes").arg(kMaxClientLine));
}

// -----------------------------------------------------------------------------

QByteArray NetworkBackend::serialize(const LogRecord& r) const
{
    if (isJson()) {
        QJsonObject o;
        o.insert(QStringLiteral("ts"), r.timestampMs);
        o.insert(QStringLiteral("level"), logLevelLabel(r.type).toUpper());
        o.insert(QStringLiteral("cat"), r.category);
        o.insert(QStringLiteral("msg"), r.msg);
        if (r.line > 0 && !r.file.isEmpty())
            o.insert(QStringLiteral("loc"),
                     QStringLiteral("%1:%2").arg(basenameOf(r.file)).arg(r.line));
        QByteArray line = QJsonDocument(o).toJson(QJsonDocument::Compact);
        line += '\n';
        return line;
    }

    if (isSyslog()) {
        // <PRI>1 TIMESTAMP HOSTNAME APP-NAME PROCID MSGID SD MSG; the
        // category goes in STRUCTURED-DATA.
        const int facility = facilityCode(m_facility);
        const int pri = (facility < 0 ? 16 : facility) * 8 + syslogSeverity(r.type);   // 16: local0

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
        QString msg = r.msg;
        msg.replace(u'\n', u' ');
        msg.replace(u'\r', u' ');

        // "-" after PROCID is MSGID.
        QString line = QStringLiteral("<%1>1 %2 %3 %4 %5 - %6 %7\n")
                           .arg(pri).arg(ts, host, app, procid, sd, msg);
        return line.toUtf8();
    }

    return logRecordToLine(r).toUtf8() + '\n';
}

void NetworkBackend::emitRecord(const LogRecord& r)
{
    if (!ensureTransport())
        return;
    const QByteArray bytes = serialize(r);
    if (m_server) {
        sendToClients(r, bytes);
        return;
    }
    enqueue(bytes);
    if (m_socket->state() == QAbstractSocket::UnconnectedState && !m_redial.isActive())
        dial();
    else
        pump();
}

void NetworkBackend::finish(const QDeadlineTimer& deadline)
{
    const auto left = [&deadline] { return int(deadline.remainingTime()); };

    if (m_server) {
        // A client may go meanwhile, its socket is there until the event loop runs.
        QList<QTcpSocket*> socks;
        for (const ClientConn* cc : std::as_const(m_clients))
            socks.append(cc->sock);
        for (QTcpSocket* sock : std::as_const(socks)) {
            while (sock->bytesToWrite() > 0 && sock->waitForBytesWritten(left())) {}
        }
        return;
    }

    if (!m_socket || (m_queue.isEmpty() && m_socket->bytesToWrite() == 0))
        return;
    // One more try, unless that is another search for a name that is not there: it can
    // take much longer than there is time.
    if (m_socket->state() == QAbstractSocket::UnconnectedState
        && m_socket->error() != QAbstractSocket::HostNotFoundError)
        dial();
    if (m_socket->state() != QAbstractSocket::UnconnectedState
        && m_socket->state() != QAbstractSocket::ConnectedState)
        m_socket->waitForConnected(left());
    do {
        pump();
    } while (m_socket->bytesToWrite() > 0 && m_socket->waitForBytesWritten(left()));
    if (m_queue.isEmpty())
        return;
    report(QStringLiteral("NetworkBackend: %1 records not sent to %2")
               .arg(m_queue.size()).arg(address()));
    m_queue.clear();
    m_queuedBytes = 0;
}

} // namespace QoreLog
