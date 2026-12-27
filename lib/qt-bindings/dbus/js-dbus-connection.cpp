#include "js-dbus-connection.h"

#include "dbus-bus.h"
#include "dbus-marshal.h"
#include "dbus-signal-relay.h"
#include "event-tracker.h"
#include "js-args.h"
#include "js-dbus-declarative.h"

#include <QDBusError>
#include <QJSEngine>
#include <QJSValueIterator>
#include <QQmlEngine>

thread_local EventTracker* JsDBusConnection::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsDBusConnection::JsDBusConnection(const QString& bus)
    : m_busName(bus)
{
}

JsDBusConnection::~JsDBusConnection()
{
    // They end in their destructors, through our members: ~QObject, which would
    // delete them too, runs when those are gone.
    qDeleteAll(findChildren<JsDBusObject*>(Qt::FindDirectChildrenOnly));
    qDeleteAll(findChildren<DbusSignalRelay*>(Qt::FindDirectChildrenOnly));
}

// -----------------------------------------------------------------------------

const QDBusConnection& JsDBusConnection::connection() const
{
    if (!m_conn)
        m_conn = busNamed(m_busName, &m_busError);
    return *m_conn;
}

bool JsDBusConnection::isConnected() const
{
    return connection().isConnected();
}

QString JsDBusConnection::lastError() const
{
    const QString error = connection().lastError().message();
    return m_busError.isEmpty() ? error : m_busError;
}

QString JsDBusConnection::baseService() const
{
    return connection().baseService();
}

void JsDBusConnection::setBus(const QString& name)
{
    // Only affects FUTURE registrations: objects already exported stay on
    // the connection they registered on.
    m_busName = name;
    m_conn.reset();
}

bool JsDBusConnection::registerService(const QString& name)
{
    return QDBusConnection(connection()).registerService(name);
}

bool JsDBusConnection::unregisterService(const QString& name)
{
    return QDBusConnection(connection()).unregisterService(name);
}

// -----------------------------------------------------------------------------
// Lifetime: while any object is exported this wrapper holds the tracker, for the
// loop must stay alive to answer calls. With an export or a subscription it is
// pinned as well: a script that drops its last reference must not have the
// connection collected from under them.

void JsDBusConnection::hold()
{
    if (m_holds++ == 0)
        m_pin.pin(this);
}

void JsDBusConnection::letGo()
{
    if (--m_holds == 0)
        m_pin.unpin(this);
}

void JsDBusConnection::incExported()
{
    if (m_exported++ == 0 && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    hold();
}

void JsDBusConnection::decExported()
{
    if (--m_exported == 0 && m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    letGo();
}

// -----------------------------------------------------------------------------
// Registration (shared by the JS descriptor path and the QML face)

JsDBusObject* JsDBusConnection::registerExport(
    const QString& path, const QString& interface,
    const QList<JsDBusVirtualObject::Method>& methods, QString* errMsg,
    const QList<JsDBusVirtualObject::Property>& properties, bool objectManager,
    const JsDBusVirtualObject::SignalTypes& signalTypes)
{
    if (!DbusMarshal::isValidObjectPath(path)) {
        *errMsg = QStringLiteral("'%1' is not a valid D-Bus object path").arg(path);
        return nullptr;
    }
    if (!DbusMarshal::isValidInterfaceName(interface)) {
        *errMsg = QStringLiteral("'%1' is not a valid D-Bus interface name "
                                 "(e.g. org.example.Foo)").arg(interface);
        return nullptr;
    }
    if (methods.isEmpty() && properties.isEmpty() && signalTypes.isEmpty() && !objectManager) {
        *errMsg = QStringLiteral("no methods, properties or signals to export");
        return nullptr;
    }
    for (const auto& p : properties) {
        if (!DbusMarshal::isValidMemberName(p.name)) {
            *errMsg = QStringLiteral("'%1' is not a valid D-Bus property name").arg(p.name);
            return nullptr;
        }
        QStringList types;
        QString err;
        if (!DbusMarshal::splitSignature(p.type, &types, &err) || types.size() != 1) {
            *errMsg = QStringLiteral("property %1 'type' must be ONE complete D-Bus "
                                     "type (got '%2')%3")
                          .arg(p.name, p.type, err.isEmpty() ? QString() : ": " + err);
            return nullptr;
        }
        // A constant is checked now; a getter's value on every read.
        QVariant probe;
        if (!p.get.isCallable() && !DbusMarshal::encodeArgument(p.value, p.type, &probe, &err)) {
            *errMsg = QStringLiteral("property %1 value: %2").arg(p.name, err);
            return nullptr;
        }
    }
    for (const auto& m : methods) {
        if (!DbusMarshal::isValidMemberName(m.name)) {
            *errMsg = QStringLiteral("'%1' is not a valid D-Bus method name").arg(m.name);
            return nullptr;
        }
        if (!m.call.isCallable()) {
            *errMsg = QStringLiteral("method %1 has no callable 'call'").arg(m.name);
            return nullptr;
        }
        // Complete types, containers included (`a{sv}`, `ay`, ...); unix fds
        // and malformed signatures are refused by splitSignature.
        QStringList types;
        QString whyNot;
        if (!DbusMarshal::splitSignature(m.inSig, &types, &whyNot)) {
            *errMsg = QStringLiteral("method %1 'in' signature: %2").arg(m.name, whyNot);
            return nullptr;
        }
        if (!DbusMarshal::splitSignature(m.outSig, &types, &whyNot)) {
            *errMsg = QStringLiteral("method %1 'out' signature: %2").arg(m.name, whyNot);
            return nullptr;
        }
    }

    for (auto it = signalTypes.cbegin(); it != signalTypes.cend(); ++it) {
        if (!DbusMarshal::isValidMemberName(it.key())) {
            *errMsg = QStringLiteral("'%1' is not a valid D-Bus signal name").arg(it.key());
            return nullptr;
        }
        QStringList types;
        QString whyNot;
        if (!DbusMarshal::splitSignature(it.value(), &types, &whyNot)) {
            *errMsg = QStringLiteral("signal %1 signature: %2").arg(it.key(), whyNot);
            return nullptr;
        }
    }

    if (!isConnected()) {
        *errMsg = QStringLiteral("%1 bus is not connected: %2")
                      .arg(m_busName, lastError());
        return nullptr;
    }

    QQmlEngine* engine = engineOf(this);
    if (!engine) {
        *errMsg = QStringLiteral("the connection belongs to no engine");
        return nullptr;
    }

    auto* handle = new JsDBusObject(this, path, interface, methods, properties,
                                    objectManager, signalTypes, *engine);
    if (!handle->doRegister()) {
        *errMsg = QStringLiteral("the path is taken");
        delete handle;
        return nullptr;
    }
    incExported();
    return handle;
}

// -----------------------------------------------------------------------------
// JS descriptor path

QObject* JsDBusConnection::exportObject(const QString& path,
                                        const QJSValue& descriptor)
{
    auto throwError = [this](const QString& what) -> QObject* {
        if (QQmlEngine* engine = engineOf(this))
            engine->throwError(QJSValue::TypeError,
                               QStringLiteral("DBusConnection.exportObject: ") + what);
        return nullptr;
    };

    if (!descriptor.isObject())
        return throwError("second argument must be a descriptor object "
                          "{ interface, methods?, properties?, signals? }");

    const bool objectManager = descriptor.property(QStringLiteral("objectManager")).toBool();
    QJSValue iface = descriptor.property(QStringLiteral("interface"));
    if (objectManager && iface.isUndefined())
        iface = QJSValue(QStringLiteral("org.freedesktop.DBus.ObjectManager"));
    if (!iface.isString() || iface.toString().isEmpty())
        return throwError("descriptor.interface must be a non-empty string");

    const QJSValue methodsVal = descriptor.property(QStringLiteral("methods"));
    if (!methodsVal.isUndefined() && !methodsVal.isObject())
        return throwError("descriptor.methods must be an object "
                          "{ MethodName: { in?, out?, call } }");

    const QJSValue propsVal = descriptor.property(QStringLiteral("properties"));
    if (!propsVal.isUndefined() && !propsVal.isObject())
        return throwError("descriptor.properties must be an object "
                          "{ PropName: { type, get | value, set? } }");

    const QJSValue signalsVal = descriptor.property(QStringLiteral("signals"));
    if (!signalsVal.isUndefined() && (!signalsVal.isObject() || signalsVal.isArray()))
        return throwError("descriptor.signals must be an object { SignalName: \"signature\" }");

    JsDBusVirtualObject::SignalTypes signalTypes;
    QJSValueIterator sit(signalsVal.isObject() ? signalsVal : QJSValue());
    while (sit.hasNext()) {
        sit.next();
        if (!sit.value().isString())
            return throwError(QStringLiteral("signal %1: must be a signature string "
                                             "(\"\" for no arguments)").arg(sit.name()));
        signalTypes.insert(sit.name(), sit.value().toString());
    }

    QList<JsDBusVirtualObject::Property> properties;
    if (propsVal.isObject()) {
        QJSValueIterator pit(propsVal);
        while (pit.hasNext()) {
            pit.next();
            const QJSValue entry = pit.value();
            if (!entry.isObject())
                return throwError(QStringLiteral("property %1: entry must be an object")
                                      .arg(pit.name()));
            JsDBusVirtualObject::Property p;
            p.name = pit.name();
            const QJSValue type = entry.property(QStringLiteral("type"));
            if (!type.isString())
                return throwError(QStringLiteral("property %1: 'type' must be a D-Bus "
                                                 "type string (e.g. \"a{qv}\")")
                                      .arg(p.name));
            p.type = type.toString();
            p.get = entry.property(QStringLiteral("get"));
            p.value = entry.property(QStringLiteral("value"));
            p.set = entry.property(QStringLiteral("set"));
            if (!p.set.isUndefined() && !p.set.isCallable())
                return throwError(QStringLiteral("property %1: 'set' must be a function")
                                      .arg(p.name));
            if (!p.get.isCallable() && p.value.isUndefined())
                return throwError(QStringLiteral("property %1: needs 'get' (a function) "
                                                 "or 'value'").arg(p.name));
            properties.append(p);
        }
    }

    QList<JsDBusVirtualObject::Method> methods;
    QJSValueIterator it(methodsVal.isObject() ? methodsVal : QJSValue());
    while (it.hasNext()) {
        it.next();
        const QString name = it.name();
        const QJSValue entry = it.value();
        if (!entry.isObject())
            return throwError(QStringLiteral("method %1: entry must be an object")
                                  .arg(name));

        JsDBusVirtualObject::Method m;
        m.name = name;

        const QJSValue call = entry.property(QStringLiteral("call"));
        if (!call.isCallable())
            return throwError(QStringLiteral("method %1: 'call' must be a function")
                                  .arg(name));
        m.call = call;

        const QJSValue inSig = entry.property(QStringLiteral("in"));
        if (!inSig.isUndefined()) {
            if (!inSig.isString())
                return throwError(QStringLiteral("method %1: 'in' must be a "
                                                 "signature string (e.g. \"o\")")
                                      .arg(name));
            m.inSig = inSig.toString();
        }

        const QJSValue outSig = entry.property(QStringLiteral("out"));
        if (!outSig.isUndefined()) {
            if (!outSig.isString())
                return throwError(QStringLiteral("method %1: 'out' must be a "
                                                 "signature string (e.g. \"u\")")
                                      .arg(name));
            m.outSig = outSig.toString();
        }

        const QJSValue async = entry.property(QStringLiteral("async"));
        if (!async.isUndefined() && !async.isBool())
            return throwError(QStringLiteral("method %1: 'async' must be a boolean")
                                  .arg(name));
        m.async = async.toBool();

        methods.append(m);
    }

    QString errMsg;
    JsDBusObject* obj = registerExport(path, iface.toString(), methods, &errMsg, properties,
                                       objectManager, signalTypes);
    if (!obj)
        return throwError(QStringLiteral("%1: %2").arg(path, errMsg));
    return obj;
}

// -----------------------------------------------------------------------------
// QML default property (declarative children)

QQmlListProperty<JsDBusObjectQml> JsDBusConnection::objects()
{
    return QQmlListProperty<JsDBusObjectQml>(
        this, this,
        [](QQmlListProperty<JsDBusObjectQml>* list, JsDBusObjectQml* obj) {
            // No setParent here: QQmlObjectCreator owns parenting and is
            // mid-creation when this runs — touching the parent chain here
            // crashes setParent_helper. The parent link is set before any
            // componentComplete fires, which is when the child resolves it.
            static_cast<JsDBusConnection*>(list->data)->m_qmlObjects.append(obj);
        },
        [](QQmlListProperty<JsDBusObjectQml>* list) -> qsizetype {
            return static_cast<JsDBusConnection*>(list->data)->m_qmlObjects.size();
        },
        [](QQmlListProperty<JsDBusObjectQml>* list, qsizetype i) -> JsDBusObjectQml* {
            return static_cast<JsDBusConnection*>(list->data)->m_qmlObjects.at(i);
        },
        [](QQmlListProperty<JsDBusObjectQml>* list) {
            static_cast<JsDBusConnection*>(list->data)->m_qmlObjects.clear();
        });
}

// -----------------------------------------------------------------------------
// Wildcard subscriptions

QObject* JsDBusConnection::subscribe(const QString& service, const QString& path,
                                     const QString& interface, const QString& member,
                                     const QJSValue& callback)
{
    QQmlEngine* engine = engineOf(this);
    if (!engine)
        return nullptr;
    if (!callback.isCallable()) {
        engine->throwError(QJSValue::TypeError,
            QStringLiteral("DBusConnection.subscribe: callback must be a function"));
        return nullptr;
    }
    if (interface.isEmpty() || member.isEmpty()) {
        engine->throwError(QJSValue::TypeError,
            QStringLiteral("DBusConnection.subscribe: interface and member are required "
                           "(service/path may be empty = any)"));
        return nullptr;
    }
    auto* relay = new DbusSignalRelay(callback, *engine, connection(), this);
    if (!relay->subscribe(service, path, interface, member, [this] { letGo(); })) {
        delete relay;
        return nullptr;
    }
    hold();
    return relay;
}
