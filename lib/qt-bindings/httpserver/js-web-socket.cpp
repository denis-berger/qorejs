#include "js-web-socket.h"
#include "event-tracker.h"
#include "js-args.h"
#include "web-socket-device.h"

#include <QNetworkRequest>
#include <QUrl>
#include <QWebSocket>
#ifndef Q_OS_WASM
// Qt for WebAssembly has no QSsl: TLS is the browser's, `caFile` and `insecure` do nothing there.
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslError>
#include <QSslSocket>
#endif

thread_local EventTracker* JsWebSocketClient::s_tracker = nullptr;

JsWebSocketClient::JsWebSocketClient(QObject* parent)
    : QObject(parent), m_sock(new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this))
{
    limitMessages(m_sock, kDefaultMaxMessage);
    m_cause.watch(m_sock, this);
    connect(m_sock, &QWebSocket::connected, this, &JsWebSocketClient::connected);
    connect(m_sock, &QWebSocket::textMessageReceived, this, &JsWebSocketClient::message);
    connect(m_sock, &QWebSocket::binaryMessageReceived, this,
            [this](const QByteArray& data) { emit binaryMessage(toScript(data)); });
    connect(m_sock, &QWebSocket::pong, this,
            [this](quint64 elapsed, const QByteArray&) { emit pong(double(elapsed)); });
    connect(m_sock, &QWebSocket::bytesWritten, this,
            [this](qint64 n) { emit bytesWritten(double(n)); });
    connect(m_sock, &QWebSocket::disconnected, this, [this] {
        emit closed(m_cause.code(m_sock), m_cause.reason(m_sock));
        releaseTracker();
    });
    connect(m_sock, &QWebSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        emit error(m_sock->errorString());
        releaseTracker();
    });
    // Connected once, here: every complaint is reported, also for open(url), and opening again
    // adds no second handler. It is waived only if the last open() asked for that.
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
    // A QWebSocket keeps the configuration of the last open(), its `caFile` too.
#ifndef Q_OS_WASM
    m_sock->setSslConfiguration(QSslConfiguration::defaultConfiguration());
#endif
    start(QNetworkRequest(QUrl(url)));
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
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    if (!caFile.isEmpty()) {
        // Replaced, not added to: with the public CAs still in there nothing would be pinned.
        const QList<QSslCertificate> cas = QSslCertificate::fromPath(caFile);
        if (cas.isEmpty())
            qWarning("WebSocket.open: caFile '%s' yielded no certificates — the "
                     "trust set is empty and the handshake will fail",
                     qPrintable(caFile));
        cfg.setCaCertificates(cas);     // fail CLOSED on an unreadable bundle
    }
    // Both: QWebSocket goes by its own configuration and does not always take the request's.
    req.setSslConfiguration(cfg);
    m_sock->setSslConfiguration(cfg);
#endif

    m_insecure = insecure;

    start(req);
}

void JsWebSocketClient::start(const QNetworkRequest& request)
{
#ifndef Q_OS_WASM
    // QWebSocket::open() would drop a connection without a word.
    if (m_sock->state() != QAbstractSocket::UnconnectedState)
        m_sock->abort();
#endif
    m_warned = false;
    retainTracker();
    m_sock->open(request);
}

QObject* JsWebSocketClient::device()
{
    if (!m_device)
        m_device = new WebSocketDevice(m_sock, {
            [sock = m_sock](const QByteArray& bytes) { return sock->sendBinaryMessage(bytes); },
            [this] { return bytesToWrite(); } }, this);
    return m_device;
}

qint64 JsWebSocketClient::send(const QJSValue& msg)
{
    if (m_sock->state() != QAbstractSocket::ConnectedState) {
        if (!m_warned)
            qWarning("WebSocket.send: not connected, the message is lost");
        m_warned = true;
        return 0;
    }
    if (const auto bytes = bytesOf(msg))
        return m_sock->sendBinaryMessage(*bytes);
    return m_sock->sendTextMessage(msg.toString());
}

qint64 JsWebSocketClient::bytesToWrite() const
{
    qint64 encrypted = 0;
#ifndef Q_OS_WASM
    // Over TLS most of it waits in the raw socket, which QWebSocket does not count.
    if (const auto* raw = m_sock->findChild<QSslSocket*>())
        encrypted = raw->encryptedBytesToWrite();
#endif
    return m_sock->bytesToWrite() + encrypted;
}

void JsWebSocketClient::setMaxAllowedIncomingMessageSize(qint64 bytes)
{
    limitMessages(m_sock, bytes);
}

qint64 JsWebSocketClient::maxAllowedIncomingMessageSize() const
{
    return qint64(m_sock->maxAllowedIncomingMessageSize());
}

void JsWebSocketClient::ping(const QJSValue& payload)
{
    m_sock->ping(payload.isString() ? payload.toString().toUtf8() : QByteArray());
}

void JsWebSocketClient::close(int code, const QString& reason)
{
    m_sock->close(QWebSocketProtocol::CloseCode(code), reason);
    abortWhenStalled(m_sock, [this] { return bytesToWrite(); });
}

void JsWebSocketClient::abort()
{
    m_sock->abort();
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
