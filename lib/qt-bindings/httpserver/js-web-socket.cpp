#include "js-web-socket.h"
#include "event-tracker.h"
#include "web-socket-device.h"

#include <QNetworkRequest>
#include <QUrl>
#include <QWebSocket>
#ifndef Q_OS_WASM
// Qt for WebAssembly has no QSsl — the browser owns TLS for the underlying
// WebSocket (and the caFile/insecure knobs are inert there by design).
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslError>
#endif

thread_local EventTracker* JsWebSocketClient::s_tracker = nullptr;
thread_local QQmlEngine*   JsWebSocketClient::s_engine  = nullptr;

JsWebSocketClient::JsWebSocketClient(QObject* parent)
    : QObject(parent), m_sock(new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this))
{
    connect(m_sock, &QWebSocket::connected, this, &JsWebSocketClient::connected);
    connect(m_sock, &QWebSocket::textMessageReceived, this, &JsWebSocketClient::message);
    connect(m_sock, &QWebSocket::binaryMessageReceived, this, &JsWebSocketClient::binaryMessage);
    connect(m_sock, &QWebSocket::pong, this,
            [this](quint64 elapsed, const QByteArray&) { emit pong(double(elapsed)); });
    connect(m_sock, &QWebSocket::disconnected, this, [this] {
        emit closed(int(m_sock->closeCode()), m_sock->closeReason());
        releaseTracker();
    });
    connect(m_sock, &QWebSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        emit error(m_sock->errorString());
        releaseTracker();
    });
    // Report every handshake complaint; only WAIVE it when the last open() asked
    // to. Connected unconditionally here so a failing wss:// stays diagnosable
    // even for the 1-arg open(), and so re-opening never stacks a second copy.
#ifndef Q_OS_WASM
    connect(m_sock, &QWebSocket::sslErrors, this,
            [this](const QList<QSslError>& errs) {
                QStringList msgs;
                msgs.reserve(errs.size());
                for (const QSslError& e : errs)
                    msgs << e.errorString();
                emit sslErrors(msgs);
                if (m_insecure)
                    m_sock->ignoreSslErrors();
            });
#endif
}

JsWebSocketClient::~JsWebSocketClient()
{
    if (m_retained)
        releaseTracker();
}

void JsWebSocketClient::open(const QString& url)
{
    m_insecure = false;          // no options -> verify the peer certificate
    // ...and the DEFAULT trust anchors. A QWebSocket keeps the configuration a
    // previous open() gave it, so an earlier `caFile` would otherwise still be
    // in force here — the same stale-state bug the m_insecure reset above fixes.
#ifndef Q_OS_WASM
    m_sock->setSslConfiguration(QSslConfiguration::defaultConfiguration());
#endif
    retainTracker();
    m_sock->open(QUrl(url));
}

void JsWebSocketClient::open(const QString& url, const QVariantMap& options)
{
    QNetworkRequest req{QUrl(url)};

    const QVariantMap headers = options.value(QStringLiteral("headers")).toMap();
    for (auto it = headers.constBegin(); it != headers.constEnd(); ++it)
        req.setRawHeader(it.key().toUtf8(), it.value().toString().toUtf8());

    const bool insecure = options.value(QStringLiteral("insecure")).toBool();
#ifndef Q_OS_WASM
    const QString caFile = options.value(QStringLiteral("caFile")).toString();
    // Set the configuration UNCONDITIONALLY: a socket keeps what a previous
    // open() gave it, so leaving it alone would carry an earlier caFile over.
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    if (!caFile.isEmpty()) {
        // REPLACE the trust anchors rather than add to them. Naming a CA file
        // is pinning — the device's cert is signed by something the system does
        // NOT trust, and that is the point. Adding would leave every public CA
        // still able to vouch for the peer, i.e. no pinning at all.
        const QList<QSslCertificate> cas = QSslCertificate::fromPath(caFile);
        if (cas.isEmpty())
            qWarning("WebSocket.open: caFile '%s' yielded no certificates — the "
                     "trust set is empty and the handshake will fail",
                     qPrintable(caFile));
        cfg.setCaCertificates(cas);     // fail CLOSED on an unreadable bundle
    }
    // BOTH doors: QWebSocket carries its own configuration into the handshake and
    // does not necessarily take the request's, so setting only one of the two
    // silently leaves the default trust set in force.
    req.setSslConfiguration(cfg);
    m_sock->setSslConfiguration(cfg);
#endif

    // `insecure` is a member, and the handler is connected ONCE (in the ctor):
    // re-opening the same socket must not stack another handler, which would
    // emit sslErrors N times and call ignoreSslErrors N times.
    m_insecure = insecure;

    retainTracker();
    m_sock->open(req);
}

QObject* JsWebSocketClient::device()
{
    if (!m_device)
        m_device = new WebSocketDevice(m_sock, this);
    return m_device;
}

void JsWebSocketClient::send(const QJSValue& msg)
{
    if (msg.isString()) {
        m_sock->sendTextMessage(msg.toString());
        return;
    }
    const QVariant v = msg.toVariant();
    if (v.metaType().id() == QMetaType::QByteArray)
        m_sock->sendBinaryMessage(v.toByteArray());
    else
        m_sock->sendTextMessage(msg.toString());
}

void JsWebSocketClient::ping(const QJSValue& payload)
{
    m_sock->ping(payload.isString() ? payload.toString().toUtf8() : QByteArray());
}

void JsWebSocketClient::close(int code, const QString& reason)
{
    m_sock->close(QWebSocketProtocol::CloseCode(code), reason);
}

QString JsWebSocketClient::url() const
{
    return m_sock->requestUrl().toString();
}

void JsWebSocketClient::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

void JsWebSocketClient::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}
