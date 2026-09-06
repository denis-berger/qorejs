#include "js-dbus-object.h"

#include "dbus-marshal.h"
#include "js-dbus-connection.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QJSEngine>

namespace {

constexpr auto kJsErrorName = "io.qorejs.Error.JsError";

void sendError(const QDBusConnection& conn, const QDBusMessage& msg,
               const QString& name, const QString& text)
{
    if (msg.isReplyRequired())
        conn.send(msg.createErrorReply(name, text));
}

} // namespace

// -----------------------------------------------------------------------------
// JsDBusVirtualObject

JsDBusVirtualObject::JsDBusVirtualObject(const QString& interface,
                                         const QList<Method>& methods,
                                         QJSEngine* engine,
                                         QObject* parent)
    : QDBusVirtualObject(parent)
    , m_interface(interface)
    , m_engine(engine)
{
    for (const Method& m : methods)
        m_methods.insert(m.name, m);
    m_introspectXml = buildIntrospectXml();
}

QString JsDBusVirtualObject::buildIntrospectXml() const
{
    QString xml = QStringLiteral("<interface name=\"%1\">").arg(m_interface);
    for (auto it = m_methods.cbegin(); it != m_methods.cend(); ++it) {
        const Method& m = it.value();
        xml += QStringLiteral("<method name=\"%1\">").arg(m.name);
        for (const QChar c : m.inSig)
            xml += QStringLiteral("<arg type=\"%1\" direction=\"in\"/>").arg(c);
        for (const QChar c : m.outSig)
            xml += QStringLiteral("<arg type=\"%1\" direction=\"out\"/>").arg(c);
        xml += QStringLiteral("</method>");
    }
    xml += QStringLiteral("</interface>");
    return xml;
}

QString JsDBusVirtualObject::introspect(const QString& path) const
{
    Q_UNUSED(path);
    return m_introspectXml;
}

bool JsDBusVirtualObject::handleMessage(const QDBusMessage& msg,
                                        const QDBusConnection& conn)
{
    if (msg.type() != QDBusMessage::MethodCallMessage)
        return false; // not ours (signals etc. never arrive here, but be explicit)

    const QString member = msg.member();

    // Introspection rides the same dispatch: registerVirtualObject does NOT
    // answer org.freedesktop.DBus.Introspectable.Introspect for us.
    if (member == QLatin1String("Introspect")) {
        const QString iface = msg.interface();
        if (iface.isEmpty() || iface == QLatin1String("org.freedesktop.DBus.Introspectable")) {
            if (msg.isReplyRequired())
                conn.send(msg.createReply(
                    { QVariant(QStringLiteral("<node>\n") + m_introspectXml
                               + QStringLiteral("\n</node>\n")) }));
            return true;
        }
    }

    // Interface is only checked when the caller specified one.
    const QString iface = msg.interface();
    if (!iface.isEmpty() && iface != m_interface) {
        sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"),
                  QStringLiteral("Object %1 has no method %2 on interface %3 "
                                 "(it serves %4)")
                      .arg(msg.path(), member, iface, m_interface));
        return true;
    }

    const auto it = m_methods.constFind(member);
    if (it == m_methods.cend() || !it->call.isCallable()) {
        sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"),
                  QStringLiteral("Object %1 has no method %2")
                      .arg(msg.path(), member));
        return true;
    }
    const Method& m = it.value();

    // Decode arguments per the declared 'in' signature. Scalars arrive as
    // plain QVariants (QDBusObjectPath etc. included) — the QDBusArgument
    // trap (quirk #18) only applies to container elements, which the export
    // rejects up front.
    const QVariantList args = msg.arguments();
    if (args.size() != m.inSig.size()) {
        sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"),
                  QStringLiteral("Method %1 expects %2 argument(s), got %3")
                      .arg(member).arg(m.inSig.size()).arg(args.size()));
        return true;
    }

    QJSValueList jsArgs;
    for (const QVariant& a : args)
        jsArgs.append(DbusMarshal::convertVariant(m_engine, a));

    QJSValue result = m.call.call(jsArgs);

    // A JS throw becomes an error reply; V4 reports the exception as an
    // error value here (unlike inside .then callbacks, quirk #17).
    if (result.isError()) {
        sendError(conn, msg, QString::fromLatin1(kJsErrorName), result.toString());
        return true;
    }

    // { __dbusError: "org.bluez.Error.Rejected", message: "..." } — the
    // caller-named D-Bus error.
    if (result.isObject()) {
        const QJSValue errName = result.property(QStringLiteral("__dbusError"));
        if (!errName.isUndefined() && errName.isString() && !errName.toString().isEmpty()) {
            const QJSValue errText = result.property(QStringLiteral("message"));
            sendError(conn, msg, errName.toString(),
                      errText.isString() && !errText.toString().isEmpty()
                          ? errText.toString() : errName.toString());
            return true;
        }
    }

    // Marshal the reply per the declared 'out' signature:
    // "" -> ignore result; 1 char -> the value itself; n chars -> a JS array.
    QVariantList outArgs;
    if (!m.outSig.isEmpty()) {
        if (m.outSig.size() == 1) {
            QVariant encoded;
            QString err;
            if (!DbusMarshal::jsValueToArgument(result, m.outSig[0], &encoded, &err)) {
                sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"),
                          QStringLiteral("Method %1 return value: %2")
                              .arg(member, err));
                return true;
            }
            outArgs.append(encoded);
        } else {
            if (!result.isArray()) {
                sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"),
                          QStringLiteral("Method %1 returns %2 values; the JS "
                                         "function must return an array")
                              .arg(member).arg(m.outSig.size()));
                return true;
            }
            for (qsizetype i = 0; i < m.outSig.size(); ++i) {
                QVariant encoded;
                QString err;
                if (!DbusMarshal::jsValueToArgument(result.property(quint32(i)),
                                                    m.outSig[i], &encoded, &err)) {
                    sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"),
                              QStringLiteral("Method %1 return value %2: %3")
                                  .arg(member).arg(i + 1).arg(err));
                    return true;
                }
                outArgs.append(encoded);
            }
        }
    }

    if (msg.isReplyRequired())
        conn.send(msg.createReply(outArgs));
    return true;
}

// -----------------------------------------------------------------------------
// JsDBusObject

JsDBusObject::JsDBusObject(JsDBusConnection* owner, const QString& path,
                           const QString& interface,
                           const QList<JsDBusVirtualObject::Method>& methods,
                           QJSEngine* engine)
    : QObject(owner)
    , m_owner(owner)
    , m_path(path)
    , m_interface(interface)
{
    m_vobj = new JsDBusVirtualObject(interface, methods, engine, this);
}

JsDBusObject::~JsDBusObject()
{
    // Runs before the children (m_vobj) are destroyed, so the virtual object
    // still outlives its registration while we unregister it.
    doUnregister();
}

void JsDBusObject::unregister()
{
    doUnregister();
}

void JsDBusObject::doUnregister()
{
    if (!m_registered)
        return;
    m_registered = false;
    m_owner->connection().unregisterObject(m_path);
    m_owner->decExported();
}

#include "js-dbus-object.moc"
