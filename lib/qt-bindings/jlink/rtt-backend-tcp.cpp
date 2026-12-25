#include "rtt-backend-tcp.h"

#include <QTcpSocket>

#include <algorithm>

namespace {
constexpr int kDefaultConnectTimeout = 5000;
// How long the other channels may go on once the first has closed.
constexpr int kLastWordsMs = 250;
}

TcpBackend::TcpBackend(QObject* parent)
    : RttBackend(parent)
{
    m_lastWords.setSingleShot(true);
    m_lastWords.setInterval(kLastWordsMs);
    connect(&m_lastWords, &QTimer::timeout, this, &TcpBackend::goFatal);
}

TcpBackend::~TcpBackend()
{
    close();
}

void TcpBackend::registerChannel(int up, int down)
{
    m_downMap.insert(up, down);
    if (down >= 0 && down != up) {
        emit warning(QStringLiteral(
                         "tcp transport: channel %1 asked for down channel %2, but an "
                         "openocd rtt server writes to the down channel matching its "
                         "own index — writes on this channel will be refused")
                         .arg(up)
                         .arg(down));
    }
}

bool TcpBackend::open(const QVariantMap& opts, QString* err)
{
    m_host = opts.value(QStringLiteral("host"), QStringLiteral("127.0.0.1")).toString();
    if (m_host.isEmpty())
        m_host = QStringLiteral("127.0.0.1");

    const QVariantMap ports = opts.value(QStringLiteral("ports")).toMap();
    if (ports.isEmpty()) {
        *err = QStringLiteral("the tcp transport requires a non-empty 'ports' map, "
                              "e.g. { 0: 9090, 1: 9091 }");
        return false;
    }

    // A JS object's keys arrive as strings, so parse rather than assume.
    m_ports.clear();
    for (auto it = ports.constBegin(); it != ports.constEnd(); ++it) {
        bool okKey = false;
        const int channel = it.key().toInt(&okKey);
        if (!okKey || channel < 0) {
            *err = QStringLiteral("ports: '%1' is not a valid channel number").arg(it.key());
            return false;
        }
        bool okPort = false;
        const int port = it.value().toInt(&okPort);
        if (!okPort || port < 1 || port > 65535) {
            *err = QStringLiteral("ports: channel %1 has an invalid port '%2'")
                       .arg(channel)
                       .arg(it.value().toString());
            return false;
        }
        m_ports.insert(channel, port);
    }

    int timeout = opts.value(QStringLiteral("connectTimeout"), kDefaultConnectTimeout).toInt();
    if (timeout <= 0)
        timeout = kDefaultConnectTimeout;

    m_closing = false;
    m_fatalEmitted = false;
    m_downReason.clear();

    // Connect synchronously so open()'s bool return is meaningful — it matches
    // the jlink transport's inherently synchronous shape, and lets a caller do
    // `if (!s.open(...)) exit(1)`.
    for (auto it = m_ports.constBegin(); it != m_ports.constEnd(); ++it) {
        const int channel = it.key();
        const int port = it.value();

        auto* sock = new QTcpSocket(this);
        sock->connectToHost(m_host, static_cast<quint16>(port));
        if (!sock->waitForConnected(timeout)) {
            *err = QStringLiteral("cannot connect to %1:%2 for channel %3: %4")
                       .arg(m_host)
                       .arg(port)
                       .arg(channel)
                       .arg(sock->errorString());
            sock->abort();
            delete sock;
            close();
            return false;
        }

        connect(sock, &QTcpSocket::readyRead, this, [this, channel, sock] {
            const QByteArray data = sock->readAll();
            if (!data.isEmpty())
                emit dataRead(channel, data);
        });
        connect(sock, &QTcpSocket::disconnected, this, [this, channel] {
            onSocketDown(channel, QStringLiteral("connection closed by peer"));
        });
        connect(sock, &QTcpSocket::errorOccurred, this, [this, channel, sock] {
            onSocketDown(channel, sock->errorString());
        });

        m_socks.insert(channel, sock);
    }

    return true;
}

void TcpBackend::onSocketDown(int channel, const QString& why)
{
    if (m_closing || m_fatalEmitted)
        return;

    // One dead channel is fatal for the whole session: openocd's rtt servers
    // die as a unit when the target or the debug session goes away, and a
    // half-live session whose log pane is silently dead while the shell still
    // works is worse than one clear error the UI can show. But the log's last lines,
    // the ones that say why, may still be on their way.
    if (m_downReason.isEmpty()) {
        m_downReason = QStringLiteral("rtt: channel %1: %2").arg(channel).arg(why);
        m_lastWords.start();
    }
    const bool allDown = std::all_of(m_socks.cbegin(), m_socks.cend(), [](const QTcpSocket* s) {
        return s->state() == QAbstractSocket::UnconnectedState;
    });
    if (allDown)
        goFatal();
}

void TcpBackend::goFatal()
{
    if (m_closing || m_fatalEmitted)
        return;
    m_fatalEmitted = true;
    m_lastWords.stop();
    for (QTcpSocket* s : std::as_const(m_socks))
        s->abort();
    emit fatal(m_downReason);
}

void TcpBackend::close()
{
    m_closing = true;
    m_lastWords.stop();
    for (QTcpSocket* s : std::as_const(m_socks)) {
        s->abort();
        s->deleteLater();
    }
    m_socks.clear();
}

bool TcpBackend::isOpen() const
{
    return !m_socks.isEmpty();
}

qint64 TcpBackend::write(int down, const QByteArray& data)
{
    if (down < 0)
        return -1;

    QTcpSocket* sock = m_socks.value(down, nullptr);
    if (!sock || sock->state() != QAbstractSocket::ConnectedState) {
        emit warning(QStringLiteral("tcp transport: no connected socket for channel %1")
                         .arg(down));
        return -1;
    }
    return sock->write(data);
}

QString TcpBackend::describe() const
{
    QStringList parts;
    QList<int> channels = m_ports.keys();
    std::sort(channels.begin(), channels.end());
    for (int c : std::as_const(channels))
        parts << QStringLiteral("ch%1:%2").arg(c).arg(m_ports.value(c));
    return QStringLiteral("%1 %2").arg(m_host, parts.join(QLatin1Char(' ')));
}
