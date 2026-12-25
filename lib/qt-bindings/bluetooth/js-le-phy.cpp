#include "js-le-phy.h"

#include <QElapsedTimer>
#include <QSocketNotifier>

#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

// The kernel's HCI socket ABI (include/net/bluetooth/hci_sock.h, hci.h),
// spelled out so the plugin needs no libbluetooth headers.
namespace {
constexpr int kAfBluetooth = 31;
constexpr int kBtprotoHci = 1;
constexpr int kSolHci = 0;
constexpr int kHciFilter = 2;
constexpr unsigned short kChannelRaw = 0;
constexpr quint8 kCommandPkt = 0x01;
constexpr quint8 kEventPkt = 0x04;
constexpr quint8 kEvtCmdComplete = 0x0e;
constexpr quint8 kEvtCmdStatus = 0x0f;
constexpr quint8 kEvtLeMeta = 0x3e;
constexpr quint8 kLePhyUpdateComplete = 0x0c;
constexpr quint16 kOpLeReadPhy = 0x2030;
constexpr quint16 kOpLeSetPhy = 0x2032;
constexpr quint8 kLeLink = 0x80;

struct SockaddrHci {
    sa_family_t family;
    unsigned short dev;
    unsigned short channel;
};
struct HciFilter {
    quint32 typeMask;
    quint32 eventMask[2];
    quint16 opcode;
};
struct __attribute__((packed)) Bdaddr {
    quint8 b[6];
};
struct HciConnInfo {
    quint16 handle;
    Bdaddr bdaddr;
    quint8 type;
    quint8 out;
    quint16 state;
    quint32 linkMode;
};
struct HciConnInfoReq {
    Bdaddr bdaddr;
    quint8 type;
    HciConnInfo info;       // conn_info[1]
};
struct HciConnListReq {
    quint16 devId;
    quint16 connNum;
    HciConnInfo info[16];
};
const unsigned long kHciGetConnList = _IOR('H', 212, int);
const unsigned long kHciGetConnInfo = _IOR('H', 213, int);

QString phyName(quint8 p)
{
    switch (p) {
    case 1: return QStringLiteral("1M");
    case 2: return QStringLiteral("2M");
    case 3: return QStringLiteral("Coded");
    default: return QStringLiteral("?(%1)").arg(p);
    }
}

bool parseAddress(const QString& s, Bdaddr* out)
{
    const QStringList parts = s.split(QLatin1Char(':'));
    if (parts.size() != 6)
        return false;
    for (int i = 0; i < 6; ++i) {
        bool ok = false;
        const uint v = parts[i].toUInt(&ok, 16);
        if (!ok || v > 0xff)
            return false;
        out->b[5 - i] = quint8(v);      // bdaddr_t is little-endian
    }
    return true;
}

quint16 le16(const QByteArray& a, int at)
{
    return quint16(quint8(a[at])) | quint16(quint8(a[at + 1])) << 8;
}
} // namespace

JsLePhy::JsLePhy(QObject* parent) : QObject(parent) {}

JsLePhy::~JsLePhy()
{
    closeSocket();
}

void JsLePhy::setAdapter(const QString& a)
{
    if (m_adapter == a)
        return;
    m_adapter = a;
    closeSocket();
    emit adapterChanged();
}

void JsLePhy::closeSocket()
{
    if (m_notifier) {
        m_notifier->setEnabled(false);
        m_notifier->deleteLater();      // we may be in its signal
        m_notifier = nullptr;
    }
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
    m_held.clear();
    m_sent.clear();
}

bool JsLePhy::ensureSocket(QString* err)
{
    if (m_fd >= 0)
        return true;
    bool ok = false;
    const int dev = m_adapter.startsWith(QLatin1String("hci")) ? m_adapter.mid(3).toInt(&ok) : -1;
    if (!ok || dev < 0) {
        *err = QStringLiteral("LePhy: adapter must be hciN, not '%1'").arg(m_adapter);
        return false;
    }
    const int fd = ::socket(kAfBluetooth, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, kBtprotoHci);
    if (fd < 0) {
        *err = QStringLiteral("LePhy: HCI socket: %1").arg(QString::fromLocal8Bit(strerror(errno)));
        return false;
    }
    SockaddrHci addr{};
    addr.family = kAfBluetooth;
    addr.dev = quint16(dev);
    addr.channel = kChannelRaw;
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) < 0) {
        *err = QStringLiteral("LePhy: bind %1: %2").arg(m_adapter, QString::fromLocal8Bit(strerror(errno)));
        ::close(fd);
        return false;
    }
    HciFilter flt{};
    flt.typeMask = 1u << kEventPkt;
    for (quint8 e : {kEvtCmdComplete, kEvtCmdStatus, kEvtLeMeta})
        flt.eventMask[e >> 5] |= 1u << (e & 31);
    if (::setsockopt(fd, kSolHci, kHciFilter, &flt, sizeof flt) < 0) {
        *err = QStringLiteral("LePhy: HCI filter: %1").arg(QString::fromLocal8Bit(strerror(errno)));
        ::close(fd);
        return false;
    }
    m_fd = fd;
    m_dev = dev;
    m_notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &JsLePhy::onReadable);
    return true;
}

int JsLePhy::handleOf(const QString& address, QString* err) const
{
    HciConnInfoReq req{};
    if (!parseAddress(address, &req.bdaddr)) {
        *err = QStringLiteral("LePhy: bad address '%1'").arg(address);
        return -1;
    }
    req.type = kLeLink;
    if (::ioctl(m_fd, kHciGetConnInfo, &req) < 0) {
        *err = QStringLiteral("LePhy: no LE link to %1 on %2 (%3)")
                   .arg(address, m_adapter, QString::fromLocal8Bit(strerror(errno)));
        return -1;
    }
    return req.info.handle;
}

// The device a connection handle belongs to, "" when the link is gone. The kernel is
// asked each time: a handle is given to the next link once its own has ended.
QString JsLePhy::addressOf(int handle) const
{
    HciConnListReq req{};
    req.devId = quint16(m_dev);
    req.connNum = sizeof req.info / sizeof req.info[0];
    if (::ioctl(m_fd, kHciGetConnList, &req) < 0)
        return QString();
    for (int i = 0; i < req.connNum && i < int(sizeof req.info / sizeof req.info[0]); ++i) {
        const quint8* b = req.info[i].bdaddr.b;
        if (req.info[i].type == kLeLink && req.info[i].handle == handle)
            return QString::asprintf("%02X:%02X:%02X:%02X:%02X:%02X", b[5], b[4], b[3], b[2], b[1], b[0]);
    }
    return QString();
}

bool JsLePhy::sendCommand(quint16 opcode, const QByteArray& params, QString* err)
{
    QByteArray pkt;
    pkt.append(char(kCommandPkt));
    pkt.append(char(opcode & 0xff));
    pkt.append(char(opcode >> 8));
    pkt.append(char(params.size()));
    pkt.append(params);
    if (::write(m_fd, pkt.constData(), size_t(pkt.size())) != pkt.size()) {
        *err = QStringLiteral("LePhy: HCI command 0x%1: %2")
                   .arg(opcode, 4, 16, QLatin1Char('0'))
                   .arg(QString::fromLocal8Bit(strerror(errno)));
        if (errno != EPERM && errno != EAGAIN)
            closeSocket();              // the adapter is gone; the next call looks again
        return false;
    }
    return true;
}

static QByteArray handleBytes(int handle)
{
    QByteArray p;
    p.append(char(handle & 0xff));
    p.append(char((handle >> 8) & 0x0f));
    return p;
}

QVariantMap JsLePhy::read(const QString& address)
{
    QString err;
    int handle = -1;
    if (!ensureSocket(&err) || (handle = handleOf(address, &err)) < 0
        || !sendCommand(kOpLeReadPhy, handleBytes(handle), &err))
        return {{QStringLiteral("error"), err}};
    // Wait for its Command Complete. Other events are held back: a handler of theirs
    // may close this socket or call read() itself.
    m_notifier->setEnabled(false);
    QVariantMap out{{QStringLiteral("error"), QStringLiteral("LePhy: no answer from %1").arg(m_adapter)}};
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 1000) {
        pollfd p{m_fd, POLLIN, 0};
        if (::poll(&p, 1, int(1000 - t.elapsed())) <= 0)
            break;
        char buf[260];
        const ssize_t n = ::read(m_fd, buf, sizeof buf);
        if (n < 0 && (errno == EAGAIN || errno == EINTR))
            continue;
        if (n <= 0)
            break;                      // the adapter went; onReadable() says so
        const QByteArray ev(buf, int(n));
        if (n >= 11 && quint8(ev[0]) == kEventPkt && quint8(ev[1]) == kEvtCmdComplete
            && le16(ev, 4) == kOpLeReadPhy) {
            // pkt evt plen ncmd opcode(2) status handle(2) tx rx
            const quint8 status = quint8(ev[6]);
            if (status != 0)
                out = {{QStringLiteral("error"),
                        QStringLiteral("LePhy: LE Read PHY status 0x%1").arg(status, 2, 16, QLatin1Char('0'))}};
            else
                out = {{QStringLiteral("tx"), phyName(quint8(ev[9]))},
                       {QStringLiteral("rx"), phyName(quint8(ev[10]))}};
            break;
        }
        m_held.append(ev);
    }
    m_notifier->setEnabled(true);
    if (!m_held.isEmpty())
        QMetaObject::invokeMethod(this, &JsLePhy::deliverHeld, Qt::QueuedConnection);
    return out;
}

bool JsLePhy::request(const QString& address, const QString& phys, const QString& coding)
{
    quint8 mask = 0;
    for (const QString& p : phys.toLower().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString t = p.trimmed();
        if (t == QLatin1String("1m")) mask |= 0x01;
        else if (t == QLatin1String("2m")) mask |= 0x02;
        else if (t == QLatin1String("coded")) mask |= 0x04;
        else {
            emit errorOccurred(QStringLiteral("LePhy: unknown PHY '%1' (1m, 2m, coded)").arg(t));
            return false;
        }
    }
    if (!mask) {
        emit errorOccurred(QStringLiteral("LePhy: no PHY given"));
        return false;
    }
    const QString c = coding.toLower();
    if (!c.isEmpty() && c != QLatin1String("s2") && c != QLatin1String("s8")) {
        emit errorOccurred(QStringLiteral("LePhy: unknown coding '%1' (s2, s8)").arg(coding));
        return false;
    }
    const quint8 options = c == QLatin1String("s2") ? 1 : c == QLatin1String("s8") ? 2 : 0;
    QString err;
    int handle = -1;
    if (!ensureSocket(&err) || (handle = handleOf(address, &err)) < 0) {
        emit errorOccurred(err);
        return false;
    }
    // handle(2) all_phys tx_phys rx_phys phy_options(2); all_phys 0 = both given.
    QByteArray params = handleBytes(handle);
    params.append(char(0));
    params.append(char(mask));
    params.append(char(mask));
    params.append(char(options));
    params.append(char(0));
    if (!sendCommand(kOpLeSetPhy, params, &err)) {
        emit errorOccurred(err);
        return false;
    }
    m_sent.append(address);
    return true;
}

void JsLePhy::deliverHeld()
{
    while (!m_held.isEmpty())
        handleEvent(m_held.takeFirst());
}

void JsLePhy::onReadable()
{
    deliverHeld();                      // first come, first told
    char buf[260];
    const int fd = m_fd;
    while (m_fd == fd && fd >= 0) {      // a handler may close it
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            handleEvent(QByteArray(buf, int(n)));
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return;
        closeSocket();
        emit errorOccurred(QStringLiteral("LePhy: adapter %1 is gone").arg(m_adapter));
        return;
    }
}

void JsLePhy::handleEvent(const QByteArray& ev)
{
    if (ev.size() < 3 || quint8(ev[0]) != kEventPkt)
        return;
    const quint8 code = quint8(ev[1]);
    if (code == kEvtCmdStatus && ev.size() >= 7 && le16(ev, 5) == kOpLeSetPhy) {
        // pkt evt plen status ncmd opcode(2)
        const quint8 status = quint8(ev[3]);
        if (m_sent.isEmpty())
            return;                     // somebody else's command
        const QString addr = m_sent.takeFirst();
        if (status != 0) {
            emit errorOccurred(QStringLiteral("LePhy: LE Set PHY to %1 refused (status 0x%2)")
                                   .arg(addr).arg(status, 2, 16, QLatin1Char('0')));
        }
        return;
    }
    if (code == kEvtLeMeta && ev.size() >= 9 && quint8(ev[3]) == kLePhyUpdateComplete) {
        // pkt evt plen sub status handle(2) tx rx
        const quint8 status = quint8(ev[4]);
        emit updated(addressOf(le16(ev, 5) & 0x0fff), phyName(quint8(ev[7])), phyName(quint8(ev[8])), status);
    }
}
