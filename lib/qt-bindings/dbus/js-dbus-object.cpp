#include "js-dbus-object.h"

#include "dbus-marshal.h"
#include "js-dbus-connection.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QJSEngine>

namespace {

constexpr auto kJsErrorName = "io.qorejs.Error.JsError";
constexpr auto kPropertiesIface = "org.freedesktop.DBus.Properties";
constexpr auto kObjectManagerIface = "org.freedesktop.DBus.ObjectManager";

void sendError(const QDBusConnection& conn, const QDBusMessage& msg,
               const QString& name, const QString& text)
{
    if (msg.isReplyRequired())
        conn.send(msg.createErrorReply(name, text));
}

// The reply body for a method's JS result (a synchronous return or a
// resolve()d value): a { __dbusError, message } object => false with the
// named error; otherwise encoded per the 'out' types ("" -> nothing; 1 type
// -> the value itself; n types -> a JS array). An encoding failure => false
// with InvalidArgs.
bool replyArgs(const QJSValue& result, const QStringList& outTypes,
               const QString& member, QVariantList* outArgs,
               QString* errName, QString* errText)
{
    if (result.isObject()) {
        const QJSValue name = result.property(QStringLiteral("__dbusError"));
        if (name.isString() && !name.toString().isEmpty()) {
            const QJSValue text = result.property(QStringLiteral("message"));
            *errName = name.toString();
            *errText = text.isString() && !text.toString().isEmpty()
                           ? text.toString() : name.toString();
            return false;
        }
    }
    if (outTypes.isEmpty())
        return true;
    *errName = QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs");
    if (outTypes.size() == 1) {
        QVariant encoded;
        QString err;
        if (!DbusMarshal::encodeArgument(result, outTypes[0], &encoded, &err)) {
            *errText = QStringLiteral("Method %1 return value: %2").arg(member, err);
            return false;
        }
        outArgs->append(encoded);
        return true;
    }
    if (!result.isArray()) {
        *errText = QStringLiteral("Method %1 returns %2 values; the JS function "
                                  "must return an array").arg(member).arg(outTypes.size());
        return false;
    }
    for (qsizetype i = 0; i < outTypes.size(); ++i) {
        QVariant encoded;
        QString err;
        if (!DbusMarshal::encodeArgument(result.property(quint32(i)), outTypes[i],
                                         &encoded, &err)) {
            *errText = QStringLiteral("Method %1 return value %2: %3")
                           .arg(member).arg(i + 1).arg(err);
            return false;
        }
        outArgs->append(encoded);
    }
    return true;
}

} // namespace

// -----------------------------------------------------------------------------
// JsDBusVirtualObject

JsDBusVirtualObject::JsDBusVirtualObject(const QString& interface,
                                         const QList<Method>& methods,
                                         const QList<Property>& properties,
                                         QJSEngine* engine,
                                         QObject* parent)
    : QDBusVirtualObject(parent)
    , m_interface(interface)
    , m_engine(engine)
{
    for (const Method& m : methods)
        m_methods.insert(m.name, m);
    for (const Property& p : properties)
        m_props.insert(p.name, p);
    m_introspectXml = buildIntrospectXml();
}

QString JsDBusVirtualObject::buildIntrospectXml() const
{
    QString xml = QStringLiteral("<interface name=\"%1\">").arg(m_interface);
    for (auto it = m_methods.cbegin(); it != m_methods.cend(); ++it) {
        const Method& m = it.value();
        xml += QStringLiteral("<method name=\"%1\">").arg(m.name);
        QStringList types;
        QString err;
        DbusMarshal::splitSignature(m.inSig, &types, &err);   // validated at export
        for (const QString& t : types)
            xml += QStringLiteral("<arg type=\"%1\" direction=\"in\"/>").arg(t);
        DbusMarshal::splitSignature(m.outSig, &types, &err);
        for (const QString& t : types)
            xml += QStringLiteral("<arg type=\"%1\" direction=\"out\"/>").arg(t);
        xml += QStringLiteral("</method>");
    }
    for (auto it = m_props.cbegin(); it != m_props.cend(); ++it)
        xml += QStringLiteral("<property name=\"%1\" type=\"%2\" access=\"%3\"/>")
                   .arg(it->name, it->type,
                        it->set.isCallable() ? QStringLiteral("readwrite")
                                             : QStringLiteral("read"));
    xml += QStringLiteral("</interface>");
    if (m_managedObjects)
        xml += QStringLiteral(
            "<interface name=\"org.freedesktop.DBus.ObjectManager\">"
            "<method name=\"GetManagedObjects\">"
            "<arg type=\"a{oa{sa{sv}}}\" direction=\"out\"/></method>"
            "<signal name=\"InterfacesAdded\"><arg type=\"o\"/><arg type=\"a{sa{sv}}\"/></signal>"
            "<signal name=\"InterfacesRemoved\"><arg type=\"o\"/><arg type=\"as\"/></signal>"
            "</interface>");
    if (!m_props.isEmpty())
        xml += QStringLiteral(
            "<interface name=\"org.freedesktop.DBus.Properties\">"
            "<method name=\"Get\"><arg type=\"s\" direction=\"in\"/>"
            "<arg type=\"s\" direction=\"in\"/><arg type=\"v\" direction=\"out\"/></method>"
            "<method name=\"GetAll\"><arg type=\"s\" direction=\"in\"/>"
            "<arg type=\"a{sv}\" direction=\"out\"/></method>"
            "<method name=\"Set\"><arg type=\"s\" direction=\"in\"/>"
            "<arg type=\"s\" direction=\"in\"/><arg type=\"v\" direction=\"in\"/></method>"
            "<signal name=\"PropertiesChanged\"><arg type=\"s\"/><arg type=\"a{sv}\"/>"
            "<arg type=\"as\"/></signal></interface>");
    return xml;
}

void JsDBusVirtualObject::setObjectManager(ManagedObjectsProvider provider)
{
    m_managedObjects = std::move(provider);
    m_introspectXml = buildIntrospectXml();
}

bool JsDBusVirtualObject::allProperties(QVariantMap* out, QString* err) const
{
    out->clear();
    for (auto it = m_props.cbegin(); it != m_props.cend(); ++it) {
        QVariant enc;
        if (!readProperty(*it, &enc, err))
            return false;
        out->insert(it->name, enc);
    }
    return true;
}

bool JsDBusVirtualObject::readProperty(const Property& p, QVariant* out,
                                       QString* err) const
{
    const QJSValue v = p.get.isCallable() ? p.get.call() : p.value;
    if (v.isError()) {
        *err = QStringLiteral("property %1 getter threw: %2").arg(p.name, v.toString());
        return false;
    }
    if (!DbusMarshal::encodeArgument(v, p.type, out, err)) {
        *err = QStringLiteral("property %1 (%2): %3").arg(p.name, p.type, *err);
        return false;
    }
    return true;
}

bool JsDBusVirtualObject::emitPropertiesChanged(const QDBusConnection& conn,
                                                const QString& path,
                                                const QStringList& names,
                                                QString* err) const
{
    // a{sv}: a QVariantMap wraps each value in a variant itself, so the
    // encoded values go in bare (a QDBusVariant here would nest v-in-v).
    QVariantMap changed;
    const QStringList which = names.isEmpty() ? m_props.keys() : names;
    for (const QString& n : which) {
        const auto it = m_props.constFind(n);
        if (it == m_props.cend()) {
            *err = QStringLiteral("no property %1").arg(n);
            return false;
        }
        QVariant enc;
        if (!readProperty(*it, &enc, err))
            return false;
        changed.insert(n, enc);
    }
    QDBusMessage sig = QDBusMessage::createSignal(path, QString::fromLatin1(kPropertiesIface),
                                                  QStringLiteral("PropertiesChanged"));
    sig << m_interface << changed << QStringList();
    return conn.send(sig);
}

bool JsDBusVirtualObject::handleProperties(const QDBusMessage& msg,
                                           const QDBusConnection& conn)
{
    const QString member = msg.member();
    const QVariantList args = msg.arguments();
    const QString iface = args.isEmpty() ? QString() : args.at(0).toString();
    const bool ours = iface.isEmpty() || iface == m_interface;

    if (member == QLatin1String("GetAll") && args.size() == 1) {
        QVariantMap all;   // another interface's GetAll: empty, not an error
        QString err;
        if (ours && !allProperties(&all, &err)) {
            sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.Failed"), err);
            return true;
        }
        if (msg.isReplyRequired())
            conn.send(msg.createReply({ QVariant(all) }));
        return true;
    }
    if (member == QLatin1String("Get") && args.size() == 2) {
        const QString name = args.at(1).toString();
        const auto it = m_props.constFind(name);
        if (!ours || it == m_props.cend()) {
            sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.UnknownProperty"),
                      QStringLiteral("No property %1 on interface %2").arg(name, iface));
            return true;
        }
        QVariant enc;
        QString err;
        if (!readProperty(*it, &enc, &err)) {
            sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.Failed"), err);
            return true;
        }
        if (msg.isReplyRequired())
            conn.send(msg.createReply({ QVariant::fromValue(QDBusVariant(enc)) }));
        return true;
    }
    if (member == QLatin1String("Set") && args.size() == 3) {
        const QString name = args.at(1).toString();
        const auto it = m_props.constFind(name);
        if (!ours || it == m_props.cend()) {
            sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.UnknownProperty"),
                      QStringLiteral("No property %1 on interface %2").arg(name, iface));
            return true;
        }
        if (!it->set.isCallable()) {
            sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.PropertyReadOnly"),
                      QStringLiteral("Property %1 is read-only").arg(name));
            return true;
        }
        // The value arrives as a QDBusVariant; the decoder unwraps it.
        const QJSValue r = it->set.call({ DbusMarshal::convertVariant(m_engine, args.at(2)) });
        if (r.isError()) {
            sendError(conn, msg, QString::fromLatin1(kJsErrorName), r.toString());
            return true;
        }
        if (msg.isReplyRequired())
            conn.send(msg.createReply());
        return true;
    }
    sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"),
              QStringLiteral("Unknown method %1.%2 or wrong argument count")
                  .arg(QString::fromLatin1(kPropertiesIface), member));
    return true;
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
    if (!m_props.isEmpty() && iface == QLatin1String(kPropertiesIface))
        return handleProperties(msg, conn);
    if (m_managedObjects && iface == QLatin1String(kObjectManagerIface)
        && member == QLatin1String("GetManagedObjects")) {
        QVariant objects;
        QString err;
        if (!m_managedObjects(&objects, &err)) {
            sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.Failed"), err);
            return true;
        }
        if (msg.isReplyRequired())
            conn.send(msg.createReply({ objects }));
        return true;
    }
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

    // Decode arguments: one per complete type of the declared 'in' signature.
    // Scalars arrive as plain QVariants (QDBusObjectPath etc. included);
    // containers as QDBusArgument, which convertVariant walks with typed `>>`
    // (the quirk-#18 trap is a `>> QVariant&` on a non-'v' element).
    QStringList inTypes, outTypes;
    QString sigErr;
    DbusMarshal::splitSignature(m.inSig, &inTypes, &sigErr);   // validated at export
    DbusMarshal::splitSignature(m.outSig, &outTypes, &sigErr);
    const QVariantList args = msg.arguments();
    if (args.size() != inTypes.size()) {
        sendError(conn, msg, QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"),
                  QStringLiteral("Method %1 expects %2 argument(s), got %3")
                      .arg(member).arg(inTypes.size()).arg(args.size()));
        return true;
    }

    QJSValueList jsArgs;
    for (const QVariant& a : args)
        jsArgs.append(DbusMarshal::convertVariant(m_engine, a));

    if (m.async) {
        // A virtual object's call is never auto-answered, so keeping the
        // message is all a delayed reply needs.
        auto* pending = new JsDBusPendingReply(msg, conn, outTypes);
        QJSEngine::setObjectOwnership(pending, QJSEngine::JavaScriptOwnership);
        jsArgs.append(m_engine->newQObject(pending));
        const QJSValue r = m.call.call(jsArgs);
        if (r.isError())
            pending->reject(QString::fromLatin1(kJsErrorName), r.toString());
        return true;
    }

    QJSValue result = m.call.call(jsArgs);

    // A JS throw becomes an error reply; V4 reports the exception as an
    // error value here (unlike inside .then callbacks, quirk #17).
    if (result.isError()) {
        sendError(conn, msg, QString::fromLatin1(kJsErrorName), result.toString());
        return true;
    }

    QVariantList outArgs;
    QString errName, errText;
    if (!replyArgs(result, outTypes, member, &outArgs, &errName, &errText)) {
        sendError(conn, msg, errName, errText);
        return true;
    }

    if (msg.isReplyRequired())
        conn.send(msg.createReply(outArgs));
    return true;
}

// -----------------------------------------------------------------------------
// JsDBusPendingReply

JsDBusPendingReply::JsDBusPendingReply(const QDBusMessage& call,
                                       const QDBusConnection& conn,
                                       const QStringList& outTypes)
    : m_call(call)
    , m_conn(conn)
    , m_outTypes(outTypes)
{
    m_call.setDelayedReply(true);
}

JsDBusPendingReply::~JsDBusPendingReply()
{
    if (!m_answered)
        sendError(m_conn, m_call, QStringLiteral("io.qorejs.Error.NoReply"),
                  QStringLiteral("Method %1 was never answered").arg(m_call.member()));
}

void JsDBusPendingReply::resolve(const QJSValue& value)
{
    if (m_answered)
        return;
    m_answered = true;
    QVariantList outArgs;
    QString errName, errText;
    if (!replyArgs(value, m_outTypes, m_call.member(), &outArgs, &errName, &errText)) {
        sendError(m_conn, m_call, errName, errText);
        return;
    }
    if (m_call.isReplyRequired())
        m_conn.send(m_call.createReply(outArgs));
}

void JsDBusPendingReply::reject(const QString& name, const QString& message)
{
    if (m_answered)
        return;
    m_answered = true;
    sendError(m_conn, m_call, name.isEmpty() ? QString::fromLatin1(kJsErrorName) : name,
              message.isEmpty() ? name : message);
}

// -----------------------------------------------------------------------------
// JsDBusObject

JsDBusObject::JsDBusObject(JsDBusConnection* owner, const QString& path,
                           const QString& interface,
                           const QList<JsDBusVirtualObject::Method>& methods,
                           const QList<JsDBusVirtualObject::Property>& properties,
                           bool objectManager,
                           QJSEngine* engine)
    : QObject(owner)
    , m_owner(owner)
    , m_engine(engine)
    , m_path(path)
    , m_interface(interface)
{
    m_vobj = new JsDBusVirtualObject(interface, methods, properties, engine, this);
    if (objectManager)
        m_vobj->setObjectManager([this](QVariant* out, QString* err) {
            return m_owner->managedObjectsUnder(m_path, out, err);
        });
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

void JsDBusObject::propertiesChanged(const QStringList& names)
{
    if (!m_registered)
        return;
    QString err;
    if (!m_vobj->emitPropertiesChanged(m_owner->connection(), m_path, names, &err)
        && m_engine)
        m_engine->throwError(QJSValue::TypeError,
                             QStringLiteral("DBusObject.propertiesChanged: ") + err);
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
