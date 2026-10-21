#include "js-bluez-request.h"

#include "bluez-util.h"

#include <QDBusObjectPath>
#include <QQmlEngine>

JsBluezRequest::JsBluezRequest(const QDBusMessage& call, const QDBusConnection& conn,
                               Finish finish, QObject* parent)
    : QObject(parent), m_call(call), m_conn(conn), m_finish(std::move(finish))
{
    // A virtual object's call is never auto-answered; this marks it ours.
    m_call.setDelayedReply(true);
}

JsBluezRequest::~JsBluezRequest()
{
    if (!m_answered)
        send(m_call.createErrorReply(QStringLiteral("org.bluez.Error.Failed"),
                                     QStringLiteral("request dropped unanswered")));
}

void JsBluezRequest::dispatch(JsBluezRequest* request, const std::function<void()>& emitFn,
                              const std::function<void(JsBluezRequest*)>& fallback)
{
    emitFn();
    if (!request->m_answered && !request->m_deferred)
        fallback(request);
    if (request->m_deferred && !request->m_answered)
        QQmlEngine::setObjectOwnership(request, QQmlEngine::JavaScriptOwnership);
    else
        request->deleteLater();
}

QString JsBluezRequest::address() const
{
    return BluezUtil::addressOf(m_device);
}

void JsBluezRequest::setOptions(const QVariantMap& options)
{
    m_offset = options.value(QStringLiteral("offset")).toInt();
    m_mtu = options.value(QStringLiteral("mtu")).toInt();
    m_link = options.value(QStringLiteral("link")).toString();
    m_type = options.value(QStringLiteral("type")).toString();
    const QVariant dev = options.value(QStringLiteral("device"));
    m_device = dev.canConvert<QDBusObjectPath>() ? dev.value<QDBusObjectPath>().path()
                                                 : dev.toString();
}

void JsBluezRequest::send(const QDBusMessage& reply)
{
    m_answered = true;
    if (m_call.isReplyRequired())
        m_conn.send(reply);
}

void JsBluezRequest::defer()
{
    m_deferred = true;
}

void JsBluezRequest::resolve(const QVariant& value)
{
    if (m_answered)
        return;
    QVariantList args;
    QString errName, errText;
    if (m_finish && !m_finish(value, &args, &errName, &errText))
        send(m_call.createErrorReply(errName, errText));
    else
        send(m_call.createReply(args));
    emit answeredChanged();
}

void JsBluezRequest::reject(const QString& name, const QString& message)
{
    if (m_answered)
        return;
    const QString full = name.contains(QLatin1Char('.'))
        ? name : QStringLiteral("org.bluez.Error.") + name;
    send(m_call.createErrorReply(full, message.isEmpty() ? name : message));
    emit answeredChanged();
}
