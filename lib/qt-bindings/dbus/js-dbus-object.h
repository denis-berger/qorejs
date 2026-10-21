#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QJSValue>
#include <QObject>

#include <functional>

class QJSEngine;
class JsDBusConnection;

// The D-Bus-facing half of a service-side export. Never exposed to JS —
// JsDBusObject below is the handle. QDBusVirtualObject is a plain QObject
// subclass (no dynamic meta-object), so subclassing it is safe; the quirk-#19
// rule only forbids subclassing QDBusInterface.
//
// handleMessage dispatches each incoming method call to the JS function the
// caller declared, decodes arguments per the declared 'in' signature and
// marshals the return per the 'out' signature (complete types, containers
// included — DbusMarshal::encodeArgument). Declared properties are served over
// org.freedesktop.DBus.Properties (Get/GetAll; Set only where a `set`
// function was declared), each encoded per its ONE complete type,
// containers included (DbusMarshal::encodeArgument).
class JsDBusVirtualObject : public QDBusVirtualObject {
public:
    struct Method {
        QString  name;    // D-Bus member name, e.g. "RequestPasskey"
        QString  inSig;   // e.g. "oa{sv}" — one complete type per argument
        QString  outSig;  // e.g. "ay" — one complete type per return value
        QJSValue call;    // JS function; receives decoded args, returns
                          // the value (or array for multi-out), an object
                          // { __dbusError, message } for a D-Bus error reply,
                          // or throws for an io.qorejs.Error.JsError reply.
        bool     async = false;  // the call gets a trailing DBusPendingReply
                                 // and answers through it; its return value
                                 // is ignored (a throw still error-replies).
    };

    struct Property {
        QString  name;    // D-Bus property name, e.g. "Type"
        QString  type;    // ONE complete D-Bus type, e.g. "s" or "a{qv}"
        QJSValue get;     // JS function returning the current value; when
        QJSValue value;   // not callable, `value` is served as a constant.
        QJSValue set;     // optional JS function(decodedValue): makes the
                          // property readwrite (BlueZ writes TxPower back).
    };

    JsDBusVirtualObject(const QString& interface,
                        const QList<Method>& methods,
                        const QList<Property>& properties,
                        QJSEngine* engine,
                        QObject* parent);

    bool handleMessage(const QDBusMessage& message,
                       const QDBusConnection& connection) override;
    QString introspect(const QString& path) const override;

    // Current value of `p`, encoded for the wire (NOT wrapped in a
    // QDBusVariant — callers wrap for a bare 'v', a{sv} wraps itself).
    bool readProperty(const Property& p, QVariant* out, QString* err) const;

    // org.freedesktop.DBus.Properties.PropertiesChanged at `path` for `names`
    // (every property when empty), carrying their current values.
    bool emitPropertiesChanged(const QDBusConnection& conn, const QString& path,
                               const QStringList& names, QString* err) const;

    // Every property, encoded (the GetAll body; also what an ObjectManager
    // above this object reports for it).
    bool allProperties(QVariantMap* out, QString* err) const;

    // Serve org.freedesktop.DBus.ObjectManager.GetManagedObjects from
    // `provider` (fills an a{oa{sa{sv}}} QVariant). Set by JsDBusObject for
    // a descriptor with `objectManager: true`.
    using ManagedObjectsProvider = std::function<bool(QVariant*, QString*)>;
    void setObjectManager(ManagedObjectsProvider provider);

    QString interfaceName() const { return m_interface; }

private:
    QString buildIntrospectXml() const;
    bool handleProperties(const QDBusMessage& msg, const QDBusConnection& conn);

    QString                       m_interface;
    QHash<QString, Method>        m_methods;  // keyed by member name
    QHash<QString, Property>      m_props;    // keyed by property name
    ManagedObjectsProvider        m_managedObjects;  // set => ObjectManager
    QString                       m_introspectXml;
    QJSEngine*                    m_engine;
};

// The reply handle an `async: true` method receives as its last argument:
// resolve(value) answers like a synchronous return (same 'out' encoding, a
// { __dbusError } object included), reject(name, message) with a named
// error. The first answer wins; later ones are ignored. JS-owned: dropped
// unanswered, its destructor (on GC) replies io.qorejs.Error.NoReply so the
// caller is not left to its own timeout forever. No Promise is involved, so
// quirk #33 does not apply — JS chains `.then(v => reply.resolve(v))`.
class JsDBusPendingReply : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool answered READ answered)

public:
    JsDBusPendingReply(const QDBusMessage& call, const QDBusConnection& conn,
                       const QStringList& outTypes);
    ~JsDBusPendingReply() override;

    Q_INVOKABLE void resolve(const QJSValue& value = QJSValue());
    Q_INVOKABLE void reject(const QString& name, const QString& message = {});

    bool answered() const { return m_answered; }

private:
    QDBusMessage    m_call;
    QDBusConnection m_conn;
    QStringList     m_outTypes;
    bool            m_answered = false;
};

// JS handle for one exported object; factory-returned by
// JsDBusConnection::exportObject (parented to the connection, JsRttChannel
// shape — never JS-constructible). Being C++-parented it is already
// CppOwnership: V4 GC cannot collect it out from under the registration, so
// no GcPin is needed here; the connection pins itself while any object is
// exported.
class JsDBusObject : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString path READ path CONSTANT)
    Q_PROPERTY(QString interfaceName READ interfaceName CONSTANT)

public:
    ~JsDBusObject() override;          // unregisters if still registered

    Q_INVOKABLE void unregister();     // idempotent
    Q_INVOKABLE bool isRegistered() const { return m_registered; }
    // Emit PropertiesChanged for `names` (all properties when omitted/empty)
    // with their current values; throws TypeError if one fails to encode.
    Q_INVOKABLE void propertiesChanged(const QStringList& names = {});

    QString path() const { return m_path; }
    QString interfaceName() const { return m_interface; }

private:
    friend class JsDBusConnection;
    // Creates the virtual object as a child of the handle (registered later
    // by JsDBusConnection::registerExport).
    JsDBusObject(JsDBusConnection* owner, const QString& path,
                 const QString& interface,
                 const QList<JsDBusVirtualObject::Method>& methods,
                 const QList<JsDBusVirtualObject::Property>& properties,
                 bool objectManager,
                 QJSEngine* engine);

public:
    // C++-side (JsDBusConnection::managedObjectsUnder).
    const JsDBusVirtualObject* virtualObject() const { return m_vobj; }

    void doUnregister();

    JsDBusConnection*  m_owner;
    JsDBusVirtualObject* m_vobj;       // child of this; dies after doUnregister in ~JsDBusObject
    QJSEngine*         m_engine;
    QString            m_path;
    QString            m_interface;
    bool               m_registered = false;
};
