#include "rtt-backend-jlink.h"

#include "jlink-api.h"

#include <QByteArray>

#include <cstring>   // strnlen, for the bounded read of OpenEx's error string

namespace {

// Poll ladder. Ten wakeups a second when idle, ~100 under traffic — matched to
// what a terminal can usefully repaint.
constexpr int kMaxInterval        = 100;
constexpr int kEmptyTicksToBackoff = 20;

// Per-tick drain: keep pulling from a channel while it fills the buffer, so a
// busy channel empties in one tick — but cap it, or a firehose starves the
// event loop and the UI stops repainting.
constexpr int kReadBufSize     = 4096;
constexpr int kMaxDrainPerTick = 16;

// A USB hiccup is real and transient; a run of them is not.
constexpr int kFatalErrStreak = 3;

} // namespace

JLinkBackend::JLinkBackend(QObject* parent)
    : RttBackend(parent)
{
    m_timer.setSingleShot(false);
    connect(&m_timer, &QTimer::timeout, this, &JLinkBackend::tick);
}

JLinkBackend::~JLinkBackend()
{
    close();
}

void JLinkBackend::registerChannel(int up, int down)
{
    Q_UNUSED(down)   // RTT writes name their own channel; nothing to pre-register
    if (!m_upChannels.contains(up))
        m_upChannels.append(up);
}

void JLinkBackend::setPollInterval(int ms)
{
    m_baseInterval = qBound(1, ms, 1000);
    if (m_timer.isActive())
        m_timer.setInterval(m_baseInterval);
}

bool JLinkBackend::open(const QVariantMap& opts, QString* err)
{
    auto& api = JlinkApi::instance();
    const QString explicitPath = opts.value(QStringLiteral("libraryPath")).toString();
    if (!api.load(explicitPath)) {
        *err = api.errorString();
        return false;
    }
    if (!api.claimSession(err))
        return false;

    const auto& f = api.fns();

    m_device = opts.value(QStringLiteral("device")).toString();
    if (m_device.isEmpty()) {
        *err = QStringLiteral("the jlink transport requires a 'device' "
                              "(e.g. 'NRF52840_XXAA')");
        api.releaseSession();
        return false;
    }

    // Optional probe selection by USB serial, for a bench with several attached.
    if (opts.contains(QStringLiteral("serialNumber")) && f.emuSelectSN) {
        const quint32 sn = opts.value(QStringLiteral("serialNumber")).toUInt();
        f.emuSelectSN(sn);
    }

    // OpenEx returns NULL on success on modern DLLs, but older ones declared it
    // void — in which case the return register holds garbage. IsOpen() is the
    // authoritative test either way; the string is read ONLY for the error
    // message, and only when it is safe to.
    const char* openErr = f.openEx(nullptr, nullptr);
    if (!f.isOpen()) {
        QString detail;
        if (openErr && api.version() >= 50000 && strnlen(openErr, 256) < 256)
            detail = QStringLiteral(": ") + QString::fromLatin1(openErr);
        *err = QStringLiteral("could not open the J-Link probe%1").arg(detail);
        api.releaseSession();
        return false;
    }

    QByteArray cmd = "device=" + m_device.toLatin1();
    char cmdErr[256] = {};
    f.execCommand(cmd.constData(), cmdErr, int(sizeof cmdErr) - 1);
    if (cmdErr[0] != '\0') {
        *err = QStringLiteral("device '%1' was rejected: %2")
                   .arg(m_device, QString::fromLatin1(cmdErr));
        f.close();
        api.releaseSession();
        return false;
    }

    // 0 = JTAG, 1 = SWD, matching RttSession::Interface.
    const QString iface =
        opts.value(QStringLiteral("interface"), QStringLiteral("swd")).toString().toLower();
    f.tifSelect(iface == QLatin1String("jtag") ? 0 : 1);

    const QVariant speed = opts.value(QStringLiteral("speed"), 4000);
    if (f.setSpeed) {
        // "auto" is the DLL's 0.
        m_speedKhz = speed.toString().toLower() == QLatin1String("auto")
                         ? 0
                         : qBound(0, speed.toInt(), 50000);
        f.setSpeed(quint32(m_speedKhz));
    }

    if (f.connect() != 0) {
        *err = QStringLiteral("could not connect to target '%1' over %2")
                   .arg(m_device, iface.toUpper());
        f.close();
        api.releaseSession();
        return false;
    }

    // nullptr = auto-search for the RTT control block. This is the common case
    // and it dodges the RttStart struct entirely — whose layout is the one place
    // a wrong guess would corrupt memory, so the plugin does not guess it. A
    // caller-supplied control block address is deliberately not supported yet.
    if (opts.value(QStringLiteral("rttControlBlock")).toULongLong() != 0) {
        *err = QStringLiteral("'rttControlBlock' is not supported yet; omit it to "
                              "let the probe search for the control block");
        f.close();
        api.releaseSession();
        return false;
    }
    if (f.rttControl(jlink::RttCmdStart, nullptr) < 0) {
        *err = QStringLiteral("could not start RTT on '%1' (no control block found?)")
                   .arg(m_device);
        f.close();
        api.releaseSession();
        return false;
    }

    m_open = true;
    m_fatalEmitted = false;
    m_emptyTicks = 0;
    m_errStreak = 0;
    m_timer.start(m_baseInterval);
    return true;
}

void JLinkBackend::tick()
{
    auto& api = JlinkApi::instance();
    const auto& f = api.fns();

    bool sawBytes = false;
    char buf[kReadBufSize];

    // A copy: a handler may ask the session for another channel, which adds to the list.
    const QList<int> channels = m_upChannels;
    for (int channel : channels) {
        for (int i = 0; i < kMaxDrainPerTick; ++i) {
            const qint32 n = f.rttRead(quint32(channel), buf, quint32(sizeof buf));

            if (n > qint32(sizeof buf)) {
                // Never index past the buffer on a nonsense return.
                goFatal(QStringLiteral("RTT read returned %1 for a %2-byte buffer "
                                       "(J-Link ABI mismatch)")
                            .arg(n)
                            .arg(sizeof buf));
                return;
            }
            if (n < 0) {
                if (++m_errStreak >= kFatalErrStreak) {
                    goFatal(QStringLiteral("RTT read failed %1 times in a row (error %2)")
                                .arg(m_errStreak)
                                .arg(n));
                    return;
                }
                emit warning(QStringLiteral("rtt: transient read error %1 on channel %2")
                                 .arg(n)
                                 .arg(channel));
                if (!m_open)        // a warning handler may close too
                    return;
                break;
            }

            m_errStreak = 0;
            if (n == 0)
                break;

            sawBytes = true;
            emit dataRead(channel, QByteArray(buf, n));
            // The handler runs synchronously and may well have closed the
            // session (a UI quitting on a key, a script calling close() from a
            // data handler). Everything below this point would then be talking
            // to a shut DLL.
            if (!m_open)
                return;

            if (n < qint32(sizeof buf))
                break;   // drained this channel
        }
    }

    // The probe can go away between reads — an unplug shows up here, not as a
    // read error.
    if (!f.isOpen() || (f.isConnected && !f.isConnected())) {
        goFatal(QStringLiteral("the J-Link probe disconnected"));
        return;
    }

    if (sawBytes) {
        m_emptyTicks = 0;
        if (m_timer.interval() != m_baseInterval)
            m_timer.setInterval(m_baseInterval);
    } else if (++m_emptyTicks >= kEmptyTicksToBackoff) {
        m_emptyTicks = 0;
        const int next = qMin(m_timer.interval() * 2, kMaxInterval);
        if (next != m_timer.interval())
            m_timer.setInterval(next);
    }
}

qint64 JLinkBackend::write(int down, const QByteArray& data)
{
    if (!m_open || down < 0)
        return -1;

    const auto& f = JlinkApi::instance().fns();
    const qint32 n = f.rttWrite(quint32(down), data.constData(), quint32(data.size()));
    if (n < 0) {
        emit warning(QStringLiteral("rtt: write to channel %1 failed (error %2)")
                         .arg(down)
                         .arg(n));
        return -1;
    }

    // A keystroke should echo now, not after the backoff runs out.
    m_emptyTicks = 0;
    if (m_timer.isActive() && m_timer.interval() != m_baseInterval)
        m_timer.setInterval(m_baseInterval);

    return n;
}

void JLinkBackend::shutdownLink()
{
    m_timer.stop();
    if (!m_open)
        return;
    m_open = false;

    auto& api = JlinkApi::instance();
    const auto& f = api.fns();
    // Best-effort: the probe may already be gone, which is exactly when this
    // runs.
    f.rttControl(jlink::RttCmdStop, nullptr);
    f.close();
    api.releaseSession();
}

void JLinkBackend::close()
{
    shutdownLink();
}

void JLinkBackend::goFatal(const QString& message)
{
    if (m_fatalEmitted)
        return;
    m_fatalEmitted = true;
    shutdownLink();
    emit fatal(message);
}

QString JLinkBackend::describe() const
{
    auto& api = JlinkApi::instance();
    QString s = m_device;
    if (m_speedKhz > 0)
        s += QStringLiteral(" @%1kHz").arg(m_speedKhz);
    return QStringLiteral("%1  %2 (%3)")
        .arg(s, api.libraryPath(), api.versionString());
}
