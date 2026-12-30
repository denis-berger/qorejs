#include "js-udp-socket.h"
#include "js-args.h"

#include <QHostAddress>
#include <QNetworkDatagram>
#include <QQmlEngine>

// -----------------------------------------------------------------------------

thread_local EventTracker* JsUdpSocket::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsUdpSocket::JsUdpSocket()
    : QUdpSocket() {}

// -----------------------------------------------------------------------------

JsUdpSocket::~JsUdpSocket()
{
    releaseTracker();
}

// -----------------------------------------------------------------------------

bool JsUdpSocket::bind(int port, int mode)
{
    const auto p = portArg(this, port);
    if (!p || !QUdpSocket::bind(*p, QAbstractSocket::BindMode(mode)))
        return false;
    retainTracker();
    return true;
}

// -----------------------------------------------------------------------------

bool JsUdpSocket::bindAddress(const QString& address, int port, int mode)
{
    const auto p = portArg(this, port);
    if (!p || !QUdpSocket::bind(QHostAddress(address), *p, QAbstractSocket::BindMode(mode)))
        return false;
    retainTracker();
    return true;
}

// -----------------------------------------------------------------------------

qint64 JsUdpSocket::writeDatagram(const QJSValue& data,
                                  const QString& host, int port)
{
    const auto p = portArg(this, port);
    const auto bytes = p ? bytesArg(this, data) : std::nullopt;
    return bytes ? QUdpSocket::writeDatagram(*bytes, QHostAddress(host), *p) : -1;
}

// -----------------------------------------------------------------------------

QByteArray JsUdpSocket::readDatagram()
{
    QByteArray buf(pendingDatagramSize(), Qt::Uninitialized);
    QUdpSocket::readDatagram(buf.data(), buf.size());
    return buf;
}

// -----------------------------------------------------------------------------

// An IPv4 address that reached a dual-stack socket, without its IPv6 prefix.
static QString plainAddress(const QHostAddress& address)
{
    bool v4 = false;
    const quint32 a4 = address.toIPv4Address(&v4);
    return v4 ? QHostAddress(a4).toString() : address.toString();
}

QJSValue JsUdpSocket::receiveDatagram()
{
    QQmlEngine* engine = engineOf(this);
    if (!engine || !QUdpSocket::hasPendingDatagrams())
        return QJSValue(QJSValue::NullValue);
    const QNetworkDatagram d = QUdpSocket::receiveDatagram();
    if (!d.isValid())
        return QJSValue(QJSValue::NullValue);
    QJSValue out = engine->newObject();
    out.setProperty(QStringLiteral("data"), engine->toScriptValue(toScript(d.data())));
    out.setProperty(QStringLiteral("senderAddress"), plainAddress(d.senderAddress()));
    out.setProperty(QStringLiteral("senderPort"), d.senderPort());
    out.setProperty(QStringLiteral("destinationAddress"), plainAddress(d.destinationAddress()));
    out.setProperty(QStringLiteral("destinationPort"), d.destinationPort());
    return out;
}
