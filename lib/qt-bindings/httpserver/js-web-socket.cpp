#include "js-web-socket.h"
#include "event-tracker.h"
#include "web-socket-device.h"

#include <QNetworkRequest>
#include <QSslConfiguration>
#include <QSslError>
#include <QUrl>
#include <QWebSocket>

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
}

JsWebSocketClient::~JsWebSocketClient()
{
    if (m_retained)
        releaseTracker();
}

void JsWebSocketClient::open(const QString& url)
{
    m_insecure = false;          // no options -> verify the peer certificate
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
    const QString caFile = options.value(QStringLiteral("caFile")).toString();
    if (!caFile.isEmpty()) {
        QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
        cfg.addCaCertificates(caFile);
        req.setSslConfiguration(cfg);
    }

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
