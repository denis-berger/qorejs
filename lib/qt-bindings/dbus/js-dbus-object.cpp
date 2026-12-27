#include "js-dbus-object.h"

#include "dbus-marshal.h"
#include "gc-pin.h"
#include "js-dbus-connection.h"

#include <QDBusArgument>
#include <QDBusError>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QQmlEngine>

#include <algorithm>

namespace {

const QString kJsError            = QStringLiteral("io.qorejs.Error.JsError");
const QString kFailed             = QStringLiteral("org.freedesktop.DBus.Error.Failed");
const QString kInvalidArgs        = QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs");
const QString kUnknownMethod      = QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod");
const QString kUnknownProperty    = QStringLiteral("org.freedesktop.DBus.Error.UnknownProperty");
const QString kIntrospectableIface = QStringLiteral("org.freedesktop.DBus.Introspectable");
const QString kPropertiesIface    = QStringLiteral("org.freedesktop.DBus.Properties");
const QString kObjectManagerIface = QStringLiteral("org.freedesktop.DBus.ObjectManager");

// -----------------------------------------------------------------------------
// Answers

// What a call is answered with: values, or an error by name.
struct Answer {
    QVariantList values;
    QString      error;      // empty: the call succeeded
    QString      text;
};

Answer failure(const QString& name, const QString& text)
{
    // An error name has the form of an interface name. Any other is not sent at
    // all, and the caller would wait for its timeout.
    if (DbusMarshal::isValidInterfaceName(name))
        return { {}, name, text.isEmpty() ? name : text };
    if (name.isEmpty() || text.isEmpty())
        return { {}, kJsError, name + text };
    return { {}, kJsError, name + QStringLiteral(": ") + text };
}

void answer(const QDBusConnection& conn, const QDBusMessage& msg, const Answer& a)
{
    if (!msg.isReplyRequired())
        return;
    if (conn.send(a.error.isEmpty() ? msg.createReply(a.values)
                                    : msg.createErrorReply(a.error, a.text)))
        return;
    conn.send(msg.createErrorReply(kFailed, QStringLiteral("the answer could not be sent: %1")
                                                .arg(conn.lastError().message())));
}

// The answer for what a handler returned or threw. { __dbusError, message } is
// that error either way. A result is encoded per the 'out' types ("" -> nothing;
// 1 type -> the value itself; n types -> a JS array).
Answer answerFor(const JsOutcome& r, const QStringList& outTypes, const QString& member)
{
    if (r.value.isObject()) {
        const QJSValue name = r.value.property(QStringLiteral("__dbusError"));
        if (name.isString() && !name.toString().isEmpty()) {
            const QJSValue text = r.value.property(QStringLiteral("message"));
            return failure(name.toString(), text.isString() ? text.toString() : QString());
        }
    }
    if (r.threw)
        return failure(kJsError, r.summary());

    Answer out;
    if (outTypes.isEmpty())
        return out;
    const bool one = outTypes.size() == 1;
    if (!one && !r.value.isArray())
        return failure(kInvalidArgs, QStringLiteral("Method %1 returns %2 values; the JS function "
                                                    "must return an array")
                                         .arg(member).arg(outTypes.size()));
    for (qsizetype i = 0; i < outTypes.size(); ++i) {
        QVariant encoded;
        QString err;
        if (!DbusMarshal::encodeArgument(one ? r.value : r.value.property(quint32(i)),
                                         outTypes[i], &encoded, &err))
            return failure(kInvalidArgs,
                           QStringLiteral("Method %1 return value%2: %3")
                               .arg(member, one ? QString() : QStringLiteral(" %1").arg(i + 1), err));
        out.values.append(encoded);
    }
    return out;
}

// -----------------------------------------------------------------------------

// Whether a peer may write `value` to a property of `type`. The kinds of number are
// interchangeable where the value fits: a script that names no type sends an `i` or a `d`.
bool fitsProperty(const QVariant& value, const QJSValue& decoded, const QString& type)
{
    const QVariant held = value.value<QDBusVariant>().variant();
    const QString heldType = held.metaType() == QMetaType::fromType<QDBusArgument>()
        ? held.value<QDBusArgument>().currentSignature()
        : QString::fromLatin1(QDBusMetaType::typeToSignature(held.metaType()));
    if (heldType == type)
        return true;
    const QStringView numbers = u"ynqiuxtd";
    QVariant encoded;
    QString err;
    return heldType.size() == 1 && type.size() == 1 && numbers.contains(heldType)
        && numbers.contains(type) && DbusMarshal::encodeArgument(decoded, type, &encoded, &err);
}

} // namespace

// -----------------------------------------------------------------------------
// JsDBusVirtualObject

JsDBusVirtualObject::JsDBusVirtualObject(const QString& interface,
                                         const QList<Method>& methods,
                                         const QList<Property>& properties,
                                         bool objectManager,
                                         const SignalTypes& signalTypes,
                                         QQmlEngine& engine,
                                         QObject* parent)
    : QDBusVirtualObject(parent)
    , m_interface(interface)
    , m_objectManager(objectManager)
    , m_signalTypes(signalTypes)
    , m_engine(engine)
    , m_call(engine)
{
    for (const Method& m : methods)
        m_methods.insert(m.name, m);
    for (const Property& p : properties)
        m_props.insert(p.name, p);
    m_introspectXml = buildIntrospectXml();
}

// -----------------------------------------------------------------------------

QString JsDBusVirtualObject::buildIntrospectXml() const
{
    // A signal's arguments have no direction.
    auto args = [](const QString& signature, const QString& direction = {}) {
        QString xml, err;
        QStringList types;
        DbusMarshal::splitSignature(signature, &types, &err);   // validated at export
        for (const QString& t : std::as_const(types))
            xml += direction.isEmpty()
                ? QStringLiteral("<arg type=\"%1\"/>").arg(t)
                : QStringLiteral("<arg type=\"%1\" direction=\"%2\"/>").arg(t, direction);
        return xml;
    };

    QString own;
    for (const Method& m : m_methods)
        own += QStringLiteral("<method name=\"%1\">%2%3</method>")
                   .arg(m.name, args(m.inSig, QStringLiteral("in")),
                        args(m.outSig, QStringLiteral("out")));
    for (const Property& p : m_props)
        own += QStringLiteral("<property name=\"%1\" type=\"%2\" access=\"%3\"/>")
                   .arg(p.name, p.type,
                        p.set.isCallable() ? QStringLiteral("readwrite")
                                           : QStringLiteral("read"));

    for (auto it = m_signalTypes.cbegin(); it != m_signalTypes.cend(); ++it)
        own += QStringLiteral("<signal name=\"%1\">%2</signal>").arg(it.key(), args(it.value()));

    const QString manager = !m_objectManager ? QString() : QStringLiteral(
        "<method name=\"GetManagedObjects\">"
        "<arg type=\"a{oa{sa{sv}}}\" direction=\"out\"/></method>"
        "<signal name=\"InterfacesAdded\"><arg type=\"o\"/><arg type=\"a{sa{sv}}\"/></signal>"
        "<signal name=\"InterfacesRemoved\"><arg type=\"o\"/><arg type=\"as\"/></signal>");

    const QString element = QStringLiteral("<interface name=\"%1\">%2</interface>");
    QString xml;
    if (m_interface == kObjectManagerIface) {
        xml = element.arg(m_interface, own + manager);
    } else {
        xml = element.arg(m_interface, own);
        if (m_objectManager)
            xml += element.arg(kObjectManagerIface, manager);
    }
    if (!m_props.isEmpty())
        xml += element.arg(kPropertiesIface, QStringLiteral(
            "<method name=\"Get\"><arg type=\"s\" direction=\"in\"/>"
            "<arg type=\"s\" direction=\"in\"/><arg type=\"v\" direction=\"out\"/></method>"
            "<method name=\"GetAll\"><arg type=\"s\" direction=\"in\"/>"
            "<arg type=\"a{sv}\" direction=\"out\"/></method>"
            "<method name=\"Set\"><arg type=\"s\" direction=\"in\"/>"
            "<arg type=\"s\" direction=\"in\"/><arg type=\"v\" direction=\"in\"/></method>"
            "<signal name=\"PropertiesChanged\"><arg type=\"s\"/><arg type=\"a{sv}\"/>"
            "<arg type=\"as\"/></signal>"));
    return xml;
}

// -----------------------------------------------------------------------------

QString JsDBusVirtualObject::introspect(const QString& path) const
{
    Q_UNUSED(path);
    return m_introspectXml;
}

// -----------------------------------------------------------------------------

bool JsDBusVirtualObject::readProperty(const Property& p, QVariant* out, QString* err)
{
    const JsOutcome r = p.get.isCallable() ? m_call(p.get) : JsOutcome { p.value, false, {} };
    if (r.threw) {
        *err = QStringLiteral("property %1 getter threw: %2").arg(p.name, r.summary());
        return false;
    }
    if (!DbusMarshal::encodeArgument(r.value, p.type, out, err)) {
        *err = QStringLiteral("property %1 (%2): %3").arg(p.name, p.type, *err);
        return false;
    }
    return true;
}

// -----------------------------------------------------------------------------

bool JsDBusVirtualObject::allProperties(QVariantMap* out, QString* err)
{
    out->clear();
    for (const Property& p : std::as_const(m_props)) {
        QVariant encoded;
        if (!readProperty(p, &encoded, err))
            return false;
        out->insert(p.name, encoded);
    }
    return true;
}

// -----------------------------------------------------------------------------

bool JsDBusVirtualObject::sendSignal(const QDBusConnection& conn, const QString& path,
                                     const QString& name, const QJSValue& args,
                                     QString* err) const
{
    const auto it = m_signalTypes.constFind(name);
    if (it == m_signalTypes.cend()) {
        *err = QStringLiteral("no signal %1").arg(name);
        return false;
    }
    QVariantList values;
    if (!DbusMarshal::encodeArguments(args, *it, &values, err)) {
        *err = QStringLiteral("%1(%2): %3").arg(name, *it, *err);
        return false;
    }
    QDBusMessage sig = QDBusMessage::createSignal(path, m_interface, name);
    sig.setArguments(values);
    if (conn.send(sig))
        return true;
    *err = conn.lastError().message();
    return false;
}

// -----------------------------------------------------------------------------

bool JsDBusVirtualObject::emitPropertiesChanged(const QDBusConnection& conn,
                                                const QString& path,
                                                const QStringList& names,
                                                QString* err)
{
    const CallScope nobodyAsked(current, nullptr);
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
        QVariant encoded;
        if (!readProperty(*it, &encoded, err))
            return false;
        changed.insert(n, encoded);
    }
    QDBusMessage sig = QDBusMessage::createSignal(path, kPropertiesIface,
                                                  QStringLiteral("PropertiesChanged"));
    sig << m_interface << changed << QStringList();
    if (conn.send(sig))
        return true;
    *err = conn.lastError().message();
    return false;
}

// -----------------------------------------------------------------------------

void JsDBusVirtualObject::handleProperties(const QDBusMessage& msg, const QDBusConnection& conn)
{
    static const QHash<QString, QString> signatures {
        { QStringLiteral("GetAll"), QStringLiteral("s") },
        { QStringLiteral("Get"),    QStringLiteral("ss") },
        { QStringLiteral("Set"),    QStringLiteral("ssv") },
    };
    const CallScope scope(current, &msg);
    const QString member = msg.member();
    const QString wanted = signatures.value(member);
    if (wanted.isEmpty())
        return answer(conn, msg, failure(kUnknownMethod, QStringLiteral("Unknown method %1.%2")
                                                             .arg(kPropertiesIface, member)));
    if (msg.signature() != wanted)
        return answer(conn, msg, failure(kInvalidArgs, QStringLiteral("%1 takes '%2', got '%3'")
                                                           .arg(member, wanted, msg.signature())));

    const QVariantList args = msg.arguments();
    const QString iface = args.at(0).toString();
    const bool ours = iface.isEmpty() || iface == m_interface;
    QString err;

    if (member == QLatin1String("GetAll")) {
        QVariantMap all;   // another interface's GetAll: empty, not an error
        if (ours && !allProperties(&all, &err))
            return answer(conn, msg, failure(kFailed, err));
        return answer(conn, msg, { { QVariant(all) }, {}, {} });
    }

    const QString name = args.at(1).toString();
    const auto it = m_props.constFind(name);
    if (!ours || it == m_props.cend())
        return answer(conn, msg, failure(kUnknownProperty,
                                         QStringLiteral("No property %1 on interface %2")
                                             .arg(name, iface)));

    if (member == QLatin1String("Get")) {
        QVariant encoded;
        if (!readProperty(*it, &encoded, &err))
            return answer(conn, msg, failure(kFailed, err));
        return answer(conn, msg, { { QVariant::fromValue(QDBusVariant(encoded)) }, {}, {} });
    }

    if (!it->set.isCallable())
        return answer(conn, msg,
                      failure(QStringLiteral("org.freedesktop.DBus.Error.PropertyReadOnly"),
                              QStringLiteral("Property %1 is read-only").arg(name)));
    const QJSValue value = DbusMarshal::convertVariant(&m_engine, args.at(2));
    if (!fitsProperty(args.at(2), value, it->type))
        return answer(conn, msg, failure(kInvalidArgs, QStringLiteral("Property %1 is of type '%2'")
                                                           .arg(name, it->type)));
    answer(conn, msg, answerFor(m_call(it->set, { value }), {}, name));
}

// -----------------------------------------------------------------------------

void JsDBusVirtualObject::handleMethod(const QDBusMessage& msg, const QDBusConnection& conn)
{
    const QString member = msg.member();
    const auto it = m_methods.constFind(member);
    if (it == m_methods.cend())
        return answer(conn, msg, failure(kUnknownMethod, QStringLiteral("Object %1 has no method %2")
                                                             .arg(msg.path(), member)));
    // The function was written for the types it declares.
    if (msg.signature() != it->inSig)
        return answer(conn, msg, failure(kInvalidArgs,
                                         QStringLiteral("Method %1 takes '%2', got '%3'")
                                             .arg(member, it->inSig, msg.signature())));

    const CallScope scope(current, &msg);
    QStringList outTypes;
    QString err;
    DbusMarshal::splitSignature(it->outSig, &outTypes, &err);   // validated at export

    // Scalars arrive as plain QVariants (QDBusObjectPath etc. included);
    // containers as QDBusArgument, which convertVariant walks with typed `>>`
    // (the quirk-#18 trap is a `>> QVariant&` on a non-'v' element).
    QJSValueList jsArgs;
    const QVariantList args = msg.arguments();
    for (const QVariant& a : args)
        jsArgs.append(DbusMarshal::convertVariant(&m_engine, a));

    if (it->async) {
        // A virtual object's call is never auto-answered, so keeping the
        // message is all a delayed reply needs.
        auto* pending = new JsDBusPendingReply(msg, conn, outTypes);
        QJSEngine::setObjectOwnership(pending, QJSEngine::JavaScriptOwnership);
        jsArgs.append(m_engine.newQObject(pending));
        pending->settle(m_call(it->call, jsArgs));
        return;
    }
    answer(conn, msg, answerFor(m_call(it->call, jsArgs), outTypes, member));
}

// -----------------------------------------------------------------------------

bool JsDBusVirtualObject::handleMessage(const QDBusMessage& msg, const QDBusConnection& conn)
{
    if (msg.type() != QDBusMessage::MethodCallMessage)
        return false; // not ours (signals etc. never arrive here, but be explicit)

    const QString member = msg.member();
    const QString iface = msg.interface();      // empty when the caller named none

    // Introspection rides the same dispatch: registerVirtualObject does NOT
    // answer org.freedesktop.DBus.Introspectable.Introspect for us.
    if (member == QLatin1String("Introspect") && (iface.isEmpty() || iface == kIntrospectableIface)) {
        const QString prefix = msg.path().endsWith(u'/') ? msg.path() : msg.path() + u'/';
        QStringList children;
        const auto below = JsDBusObject::below(msg.path(), conn);
        for (const JsDBusObject* o : below)
            children << o->path().mid(prefix.size()).section(u'/', 0, 0);
        children.sort();
        children.removeDuplicates();

        QString xml = QStringLiteral("<node>\n") + m_introspectXml + u'\n';
        for (const QString& child : std::as_const(children))
            xml += QStringLiteral("<node name=\"%1\"/>\n").arg(child);
        answer(conn, msg, { { xml + QStringLiteral("</node>\n") }, {}, {} });
    } else if (!m_props.isEmpty() && iface == kPropertiesIface) {
        handleProperties(msg, conn);
    } else if (m_objectManager && iface == kObjectManagerIface
               && member == QLatin1String("GetManagedObjects")) {
        QVariant objects;
        QString err;
        if (JsDBusObject::managedObjects(msg, conn, &objects, &err))
            answer(conn, msg, { { objects }, {}, {} });
        else
            answer(conn, msg, failure(kFailed, err));
    } else if (!iface.isEmpty() && iface != m_interface) {
        answer(conn, msg, failure(kUnknownMethod,
                                  QStringLiteral("Object %1 has no method %2 on interface %3 "
                                                 "(it serves %4)")
                                      .arg(msg.path(), member, iface, m_interface)));
    } else {
        handleMethod(msg, conn);
    }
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
        answer(m_conn, m_call, failure(QStringLiteral("io.qorejs.Error.NoReply"),
                                       QStringLiteral("Method %1 was never answered")
                                           .arg(m_call.member())));
}

void JsDBusPendingReply::resolve(const QJSValue& value)
{
    if (!std::exchange(m_answered, true))
        answer(m_conn, m_call, answerFor({ value, false, {} }, m_outTypes, m_call.member()));
}

void JsDBusPendingReply::reject(const QString& name, const QString& message)
{
    if (!std::exchange(m_answered, true))
        answer(m_conn, m_call, failure(name, message));
}

void JsDBusPendingReply::settle(const JsOutcome& outcome)
{
    if (outcome.threw && !std::exchange(m_answered, true))
        answer(m_conn, m_call, answerFor(outcome, {}, m_call.member()));
}

// -----------------------------------------------------------------------------
// JsDBusObject

// Everything registered on this thread. Two DBusConnections of one bus are one
// connection to its peers.
static QList<JsDBusObject*>& registeredObjects()
{
    static thread_local QList<JsDBusObject*> objects;
    return objects;
}

JsDBusObject::JsDBusObject(JsDBusConnection* owner, const QString& path,
                           const QString& interface,
                           const QList<JsDBusVirtualObject::Method>& methods,
                           const QList<JsDBusVirtualObject::Property>& properties,
                           bool objectManager,
                           const JsDBusVirtualObject::SignalTypes& signalTypes,
                           QQmlEngine& engine)
    : QObject(owner)
    , m_owner(owner)
    , m_conn(owner->connection())
    , m_vobj(new JsDBusVirtualObject(interface, methods, properties, objectManager, signalTypes,
                                     engine, this))
    , m_engine(engine)
    , m_path(path)
    , m_interface(interface)
{
}

JsDBusObject::~JsDBusObject()
{
    // Runs before the children (m_vobj) are destroyed, so the virtual object
    // still outlives its registration while we unregister it.
    doUnregister();
}

// -----------------------------------------------------------------------------

bool JsDBusObject::doRegister()
{
    m_registered = m_conn.registerVirtualObject(m_path, m_vobj, QDBusConnection::SingleNode);
    if (m_registered)
        registeredObjects().append(this);
    return m_registered;
}

void JsDBusObject::doUnregister()
{
    if (!m_registered)
        return;
    m_registered = false;
    registeredObjects().removeOne(this);
    m_conn.unregisterObject(m_path);
    if (m_owner)
        m_owner->decExported();
}

// -----------------------------------------------------------------------------

void JsDBusObject::unregister()
{
    if (!m_registered)
        return;
    doUnregister();
    handToScript(this);
}

// -----------------------------------------------------------------------------

void JsDBusObject::emitSignal(const QString& name, const QJSValue& args)
{
    if (!m_registered)
        return;
    QString err;
    if (!m_vobj->sendSignal(m_conn, m_path, name, args, &err))
        m_engine.throwError(QJSValue::TypeError,
                            QStringLiteral("DBusObject.emitSignal: ") + err);
}

// -----------------------------------------------------------------------------

void JsDBusObject::propertiesChanged(const QStringList& names)
{
    if (!m_registered)
        return;
    QString err;
    if (!m_vobj->emitPropertiesChanged(m_conn, m_path, names, &err))
        m_engine.throwError(QJSValue::TypeError,
                            QStringLiteral("DBusObject.propertiesChanged: ") + err);
}

// -----------------------------------------------------------------------------

QList<JsDBusObject*> JsDBusObject::below(const QString& root, const QDBusConnection& conn)
{
    const QString prefix = root.endsWith(u'/') ? root : root + u'/';
    QList<JsDBusObject*> out;
    for (JsDBusObject* o : std::as_const(registeredObjects()))
        if (o->m_conn.name() == conn.name() && o->m_path.startsWith(prefix) && o->m_path != root)
            out.append(o);
    return out;
}

// -----------------------------------------------------------------------------

using DBusInterfaceMap   = QMap<QString, QVariantMap>;
using DBusManagedObjects = QMap<QDBusObjectPath, DBusInterfaceMap>;

bool JsDBusObject::managedObjects(const QDBusMessage& call, const QDBusConnection& conn,
                                  QVariant* out, QString* err)
{
    static const bool registered = [] {
        qDBusRegisterMetaType<DBusInterfaceMap>();
        qDBusRegisterMetaType<DBusManagedObjects>();
        return true;
    }();
    Q_UNUSED(registered);

    DBusManagedObjects objects;
    const auto exports = below(call.path(), conn);
    for (const JsDBusObject* o : exports) {
        const JsDBusVirtualObject::CallScope scope(o->m_vobj->current, &call);
        QVariantMap props;
        if (!o->m_vobj->allProperties(&props, err)) {
            *err = QStringLiteral("%1: %2").arg(o->m_path, *err);
            return false;
        }
        objects[QDBusObjectPath(o->m_path)].insert(o->m_interface, props);
    }
    *out = QVariant::fromValue(objects);
    return true;
}
