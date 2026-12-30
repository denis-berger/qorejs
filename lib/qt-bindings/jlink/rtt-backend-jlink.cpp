#include "rtt-backend-jlink.h"

#include "jlink-api.h"

#include <QByteArray>

#include <algorithm>
#include <cstring>   // strnlen, for the bounded read of OpenEx's error string

namespace {

// What a terminal can use: about 100 polls a second under traffic, ten when idle.
constexpr int kMaxInterval        = 100;
constexpr int kEmptyTicksToBackoff = 20;

// A channel is read until it is empty, but only so often per poll: the event loop has to run too.
constexpr int kReadBufSize     = 4096;
constexpr int kMaxDrainPerTick = 16;

// One failed read is a USB hiccup.
constexpr int kFatalErrStreak = 3;

// Input the target has not taken yet: how much, and for how long without any progress.
constexpr int kMaxUnsent       = 64 * 1024;
constexpr int kUnsentTimeoutMs = 2000;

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

bool JLinkBackend::parse(const QVariantMap& opts, Options* out, QString* err)
{
    out->device = opts.value(QStringLiteral("device")).toString();
    if (out->device.isEmpty()) {
        *err = QStringLiteral("the jlink transport requires a 'device' "
                              "(e.g. 'NRF52840_XXAA')");
        return false;
    }

    const QVariant iface = opts.value(QStringLiteral("interface"));
    const QString name = iface.toString().toLower();
    if (iface.isValid() && !iface.isNull()) {
        if (name == QLatin1String("jtag") || name == QLatin1String("0"))
            out->interface = 0;             // or RttSession.JTAG
        else if (name == QLatin1String("swd") || name == QLatin1String("1"))
            out->interface = 1;
        else {
            *err = QStringLiteral("unknown interface '%1' (expected 'swd' or 'jtag')")
                       .arg(iface.toString());
            return false;
        }
    }

    const QVariant speed = opts.value(QStringLiteral("speed"));
    if (speed.isValid() && !speed.isNull()) {
        bool ok = false;
        const int khz = speed.toInt(&ok);
        if (speed.toString().toLower() == QLatin1String("auto")) {
            out->speedKhz = 0;
        } else if (ok && khz >= 0) {
            out->speedKhz = qMin(khz, 50000);
        } else {
            *err = QStringLiteral("unknown speed '%1' (expected kHz or 'auto')")
                       .arg(speed.toString());
            return false;
        }
    }

    const QVariant serial = opts.value(QStringLiteral("serialNumber"));
    if (serial.isValid() && !serial.isNull()) {
        const double sn = serial.toDouble(&out->hasSerial);
        out->hasSerial = out->hasSerial && sn >= 0 && sn <= 0xffffffffu && sn == qint64(sn);
        if (out->hasSerial) {
            out->serial = quint32(sn);
        } else {
            *err = QStringLiteral("'%1' is not a serial number").arg(serial.toString());
            return false;
        }
    }
    return true;
}

bool JLinkBackend::open(const QVariantMap& opts, QString* err)
{
    Options options;
    if (!parse(opts, &options, err))
        return false;
    auto& api = JlinkApi::instance();
    const QString explicitPath = opts.value(QStringLiteral("libraryPath")).toString();
    if (!api.load(explicitPath)) {
        *err = api.errorString();
        return false;
    }
    if (!api.claimSession(err))
        return false;

    const auto& f = api.fns();
    m_device = options.device;
    m_speedKhz = options.speedKhz;

    // Probe selection by USB serial, for a bench with several attached. Without the
    // check OpenEx() takes any other one, and a wrong board's output looks right.
    if (options.hasSerial && (!f.emuSelectSN || f.emuSelectSN(options.serial) < 0)) {
        *err = f.emuSelectSN
            ? QStringLiteral("no J-Link probe with serial number %1").arg(options.serial)
            : QStringLiteral("this J-Link library cannot select a probe by serial number");
        api.releaseSession();
        return false;
    }

    // The text is garbage in older libraries, see FnOpenEx.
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

    f.tifSelect(options.interface);
    if (f.setSpeed)
        f.setSpeed(quint32(m_speedKhz));

    if (f.connect() != 0) {
        *err = QStringLiteral("could not connect to target '%1' over %2")
                   .arg(m_device, options.interface == 0 ? QStringLiteral("JTAG") : QStringLiteral("SWD"));
        f.close();
        api.releaseSession();
        return false;
    }

    // nullptr: the library searches for the control block. Its address could be given in a struct,
    // but the layout of that would be a guess, and a wrong one corrupts memory.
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
    m_errStreak.clear();
    m_unsent.clear();
    m_timer.start(m_baseInterval);
    return true;
}

void JLinkBackend::tick()
{
    auto& api = JlinkApi::instance();
    const auto& f = api.fns();

    bool sawBytes = false;
    char buf[kReadBufSize];

    const QList<int> writing = m_unsent.keys();
    for (int down : writing) {
        if (!flush(down))
            return;             // a warning handler closed the session
    }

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
                // A channel the firmware has not set up (yet) fails for as long as it
                // likes: told once, and fatal only when nothing else can be read.
                const int streak = ++m_errStreak[channel];
                if (streak == 1) {
                    emit warning(QStringLiteral("rtt: read error %1 on channel %2")
                                     .arg(n)
                                     .arg(channel));
                    if (!m_open)        // a warning handler may close too
                        return;
                }
                const bool allFail = std::all_of(channels.begin(), channels.end(), [this](int c) {
                    return m_errStreak.value(c) >= kFatalErrStreak;
                });
                if (allFail) {
                    goFatal(QStringLiteral("RTT read failed %1 times in a row (error %2)")
                                .arg(streak)
                                .arg(n));
                    return;
                }
                break;
            }

            m_errStreak.remove(channel);
            if (n == 0)
                break;

            sawBytes = true;
            emit dataRead(channel, QByteArray(buf, n));
            // A handler may have closed the session, and with it the library.
            if (!m_open)
                return;

            if (n < qint32(sizeof buf))
                break;   // drained this channel
        }
    }

    // An unplugged probe shows up here, not as a failed read.
    if (!f.isOpen() || (f.isConnected && !f.isConnected())) {
        goFatal(QStringLiteral("the J-Link probe disconnected"));
        return;
    }

    if (sawBytes || !m_unsent.isEmpty()) {
        m_emptyTicks = 0;
        if (m_timer.interval() != m_baseInterval)
            m_timer.setInterval(m_baseInterval);
    } else if (++m_emptyTicks >= kEmptyTicksToBackoff) {
        m_emptyTicks = 0;
        const int next = qMin(m_timer.interval() * 2, qMax(kMaxInterval, m_baseInterval));
        if (next != m_timer.interval())
            m_timer.setInterval(next);
    }
}

// Hand the target what it has room for. False when the session is closed afterwards.
bool JLinkBackend::flush(int down)
{
    Unsent& u = m_unsent[down];
    const qint32 n = JlinkApi::instance().fns().rttWrite(quint32(down), u.bytes.constData(),
                                                         quint32(u.bytes.size()));
    if (n > 0) {
        u.bytes.remove(0, qMin<qsizetype>(n, u.bytes.size()));
        u.waiting.start();
    }
    if (n >= 0 && !u.bytes.isEmpty() && u.waiting.elapsed() < kUnsentTimeoutMs)
        return true;                // the rest follows with the next poll

    const qsizetype lost = u.bytes.size();
    m_unsent.remove(down);
    if (lost > 0)
        emit warning(n < 0 ? QStringLiteral("rtt: write to channel %1 failed (error %2)")
                                 .arg(down).arg(n)
                           : QStringLiteral("rtt: channel %1 takes no input, %2 bytes dropped")
                                 .arg(down).arg(lost));
    return m_open;
}

qint64 JLinkBackend::write(int down, const QByteArray& data)
{
    if (!m_open || down < 0)
        return -1;
    if (data.isEmpty())
        return 0;
    if (m_unsent.value(down).bytes.size() + data.size() > kMaxUnsent) {
        emit warning(QStringLiteral("rtt: channel %1 has more input waiting than the target takes")
                         .arg(down));
        return -1;
    }

    const bool behind = m_unsent.contains(down);
    Unsent& u = m_unsent[down];
    u.bytes += data;
    if (!behind) {
        u.waiting.start();
        const qint32 n = JlinkApi::instance().fns().rttWrite(quint32(down), data.constData(),
                                                             quint32(data.size()));
        if (n < 0) {
            m_unsent.remove(down);
            emit warning(QStringLiteral("rtt: write to channel %1 failed (error %2)")
                             .arg(down)
                             .arg(n));
            return -1;
        }
        u.bytes.remove(0, qMin<qsizetype>(n, u.bytes.size()));
        if (u.bytes.isEmpty())
            m_unsent.remove(down);
    }

    m_emptyTicks = 0;
    if (m_timer.isActive() && m_timer.interval() != m_baseInterval)
        m_timer.setInterval(m_baseInterval);

    return data.size();
}

void JLinkBackend::shutdownLink()
{
    m_timer.stop();
    if (!m_open)
        return;
    m_open = false;

    auto& api = JlinkApi::instance();
    const auto& f = api.fns();
    // The probe may be gone, which is why this runs then.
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
