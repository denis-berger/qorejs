#include "js-rtt-session.h"

#include "event-tracker.h"
#include "jlink-api.h"
#include "js-rtt-channel.h"
#include "rtt-backend-jlink.h"
#include "rtt-backend-tcp.h"

#include <QTimer>

// Null in a host without auto-quit (qoreml). The GcPin is needed there too.
thread_local EventTracker* JsRttSession::s_tracker = nullptr;

JsRttSession::JsRttSession(QObject* parent)
    : QObject(parent)
{
}

JsRttSession::~JsRttSession()
{
    if (m_retained)
        releaseTracker();
}

JsRttChannel* JsRttSession::channel(int up, int down)
{
    if (up < 0) {
        emit warning(QStringLiteral("channel(): up channel must be >= 0"));
        return nullptr;
    }

    if (JsRttChannel* existing = m_channels.value(up, nullptr)) {
        if (down >= 0 && existing->down() < 0) {
            existing->setDown(down);            // read-only -> duplex
            if (m_backend)
                m_backend->registerChannel(up, down);
        } else if (down >= 0 && existing->down() != down) {
            emit warning(QStringLiteral("channel %1 is already bound to down channel "
                                        "%2; ignoring the request for %3")
                             .arg(up)
                             .arg(existing->down())
                             .arg(down));
        }
        return existing;
    }

    auto* ch = new JsRttChannel(up, down, this);
    m_channels.insert(up, ch);
    if (m_backend)
        m_backend->registerChannel(up, down);
    return ch;
}

qint64 JsRttSession::writeToChannel(JsRttChannel* channel, const QByteArray& bytes)
{
    if (!channel)
        return -1;
    if (!m_backend || !m_connected) {
        emit warning(QStringLiteral("channel %1: write on a session that is not open")
                         .arg(channel->up()));
        return -1;
    }
    if (channel->down() < 0) {
        emit warning(QStringLiteral("channel %1 is read-only (no down channel)")
                         .arg(channel->up()));
        return -1;
    }
    return m_backend->write(channel->down(), bytes);
}

bool JsRttSession::jlinkAvailable()
{
    auto& api = JlinkApi::instance();
    if (!api.isLoaded())
        api.load();
    if (!api.isLoaded()) {
        // A fact about this machine, no failed open(): errorString stays.
        return false;
    }
    if (m_libraryPath != api.libraryPath()) {
        m_libraryPath = api.libraryPath();
        emit libraryPathChanged();
    }
    return true;
}

QString JsRttSession::jlinkLibraryPath()
{
    return jlinkAvailable() ? JlinkApi::instance().libraryPath() : QString();
}

QString JsRttSession::jlinkVersion()
{
    return jlinkAvailable() ? JlinkApi::instance().versionString() : QString();
}

bool JsRttSession::resolveTransport(const QVariantMap& opts, Transport* out)
{
    const QVariant raw = opts.value(QStringLiteral("transport"));

    Transport t = Auto;
    if (raw.isValid() && !raw.toString().isEmpty()) {
        // A name from JS, the enum from QML. The type decides: toInt() of any text is 0, which is
        // Auto.
        bool isNumber = false;
        const int asInt = raw.toInt(&isNumber);
        if (isNumber) {
            if (asInt != Auto && asInt != JLink && asInt != Tcp)
                return fail(QStringLiteral("unknown transport %1 (expected "
                                           "RttSession.Auto, .JLink or .Tcp)")
                                .arg(asInt));
            t = static_cast<Transport>(asInt);
        } else {
            const QString name = raw.toString().trimmed().toLower();
            if (name == QLatin1String("auto"))
                t = Auto;
            else if (name == QLatin1String("jlink"))
                t = JLink;
            else if (name == QLatin1String("tcp"))
                t = Tcp;
            else
                return fail(QStringLiteral("unknown transport '%1' "
                                           "(expected 'auto', 'jlink' or 'tcp')")
                                .arg(raw.toString()));
        }
    }

    if (t != Auto) {
        *out = t;
        return true;
    }

    if (opts.contains(QStringLiteral("ports"))) {
        *out = Tcp;
        return true;
    }

    auto& api = JlinkApi::instance();
    const QString explicitPath = opts.value(QStringLiteral("libraryPath")).toString();
    if (api.load(explicitPath)) {
        *out = JLink;
        return true;
    }

    return fail(QStringLiteral("no usable transport: no 'ports' given for TCP, and %1")
                    .arg(api.errorString()));
}

bool JsRttSession::open(const QVariantMap& opts)
{
    if (m_connected)
        return fail(QStringLiteral("already open"));

    Transport t = Auto;
    if (!resolveTransport(opts, &t))
        return false;

    if (opts.contains(QStringLiteral("pollInterval")))
        setPollInterval(opts.value(QStringLiteral("pollInterval")).toInt());

    if (t == JLink) {
        // First, so that a missing library is not reported as a failed connection.
        auto& api = JlinkApi::instance();
        const QString explicitPath = opts.value(QStringLiteral("libraryPath")).toString();
        if (!api.load(explicitPath))
            return fail(api.errorString());
        if (opts.value(QStringLiteral("device")).toString().isEmpty())
            return fail(QStringLiteral("the jlink transport requires a 'device' "
                                       "(e.g. 'NRF52840_XXAA')"));
    }

    // The backend looks at the ports themselves.
    if (t == Tcp && !opts.contains(QStringLiteral("ports")))
        return fail(QStringLiteral("the tcp transport requires a 'ports' map, "
                                   "e.g. { 0: 9090, 1: 9091 }"));

    if (m_transport != t) {
        m_transport = t;
        emit transportChanged();
    }

    RttBackend* backend = (t == Tcp) ? static_cast<RttBackend*>(new TcpBackend(this))
                                     : static_cast<RttBackend*>(new JLinkBackend(this));

    connect(backend, &RttBackend::dataRead, this, [this](int up, const QByteArray& raw) {
        if (JsRttChannel* ch = m_channels.value(up, nullptr))
            ch->feed(raw);
    });
    connect(backend, &RttBackend::warning, this, &JsRttSession::warning);
    connect(backend, &RttBackend::fatal, this, &JsRttSession::onBackendFatal);

    for (auto it = m_channels.constBegin(); it != m_channels.constEnd(); ++it)
        backend->registerChannel(it.key(), it.value()->down());
    backend->setPollInterval(m_pollInterval);

    QString err;
    if (!backend->open(opts, &err)) {
        delete backend;
        return fail(err);
    }

    m_backend = backend;
    m_connected = true;
    setErrorString(QString());
    retainTracker();

    emit connectedChanged();
    emit descriptionChanged();
    // Queued, for a handler that is connected right after open(). Not when it closed the session
    // at once.
    QTimer::singleShot(0, this, [this, open = ++m_opens] {
        if (m_connected && open == m_opens)
            emit opened();
    });
    return true;
}

void JsRttSession::teardown()
{
    if (m_backend) {
        m_backend->close();
        m_backend->deleteLater();
        m_backend = nullptr;
    }
    for (JsRttChannel* ch : std::as_const(m_channels))
        ch->clearPending();

    const bool was = m_connected;
    m_connected = false;
    if (was)
        emit connectedChanged();
    emit descriptionChanged();
    releaseTracker();
}

void JsRttSession::close()
{
    if (!m_connected && !m_backend)
        return;   // idempotent
    teardown();
    emit closed();
}

void JsRttSession::onBackendFatal(const QString& message)
{
    if (!m_connected && !m_backend)
        return;   // already down; a backend must emit fatal() at most once
    setErrorString(message);
    teardown();
    emit error(message);
    emit closed();
}

QString JsRttSession::description() const
{
    return m_backend ? m_backend->describe() : QString();
}

void JsRttSession::setLineEnding(const QString& eol)
{
    if (eol == m_lineEnding)
        return;
    m_lineEnding = eol;
    emit lineEndingChanged();
}

void JsRttSession::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

void JsRttSession::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}

void JsRttSession::setPollInterval(int ms)
{
    const int clamped = qBound(1, ms, 1000);
    if (clamped == m_pollInterval)
        return;
    m_pollInterval = clamped;
    if (m_backend)
        m_backend->setPollInterval(clamped);
    emit pollIntervalChanged();
}

void JsRttSession::setErrorString(const QString& s)
{
    if (s == m_errorString)
        return;
    m_errorString = s;
    emit errorStringChanged();
}

bool JsRttSession::fail(const QString& message)
{
    setErrorString(message);
    return false;
}
