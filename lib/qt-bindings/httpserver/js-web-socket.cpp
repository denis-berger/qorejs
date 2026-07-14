#include "js-web-socket.h"
#include "event-tracker.h"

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
    connect(m_sock, &QWebSocket::disconnected, this, [this] {
        emit closed();
        releaseTracker();
    });
    connect(m_sock, &QWebSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        emit error(m_sock->errorString());
        releaseTracker();
    });
}

JsWebSocketClient::~JsWebSocketClient()
{
    if (m_retained)
        releaseTracker();
}

void JsWebSocketClient::open(const QString& url)
{
    retainTracker();
    m_sock->open(QUrl(url));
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

void JsWebSocketClient::close()
{
    m_sock->close();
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
}

void JsWebSocketClient::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
}
