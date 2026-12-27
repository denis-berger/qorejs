#pragma once

#include "js-call.h"
#include "js-dbus-message.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QHash>
#include <QJSValue>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QScopedValueRollback>

class QQmlEngine;
class JsDBusConnection;

// The D-Bus-facing half of a service-side export. Never exposed to JS —
// JsDBusObject below is the handle. QDBusVirtualObject is a plain QObject
// subclass (no dynamic meta-object), so subclassing it is safe; the quirk-#19
// rule only forbids subclassing QDBusInterface.
//
// handleMessage dispatches each incoming method call to the JS function the
// caller declared: a call whose signature is not the declared 'in' is refused,
// the result is marshalled per the 'out' signature (complete types, containers
// included — DbusMarshal::encodeArgument). Declared properties are served over
// org.freedesktop.DBus.Properties (Get/GetAll; Set only where a `set`
// function was declared), each encoded per its ONE complete type.
class JsDBusVirtualObject : public QDBusVirtualObject {
public:
    struct Method {
        QString  name;    // D-Bus member name, e.g. "RequestPasskey"
        QString  inSig;   // e.g. "oa{sv}" — one complete type per argument
        QString  outSig;  // e.g. "ay" — one complete type per return value
        QJSValue call;    // JS function; receives decoded args, returns
                          // the value (or array for multi-out). Returning or
                          // throwing { __dbusError, message } answers that
                          // error, throwing anything else
                          // io.qorejs.Error.JsError.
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

    using SignalTypes = QMap<QString, QString>;     // signal name -> signature

    JsDBusVirtualObject(const QString& interface,
                        const QList<Method>& methods,
                        const QList<Property>& properties,
                        bool objectManager,
                        const SignalTypes& signalTypes,
                        QQmlEngine& engine,
                        QObject* parent);

    bool handleMessage(const QDBusMessage& message,
                       const QDBusConnection& connection) override;
    QString introspect(const QString& path) const override;

    // org.freedesktop.DBus.Properties.PropertiesChanged at `path` for `names`
    // (every property when empty), carrying their current values.
    bool emitPropertiesChanged(const QDBusConnection& conn, const QString& path,
                               const QStringList& names, QString* err);

    // The declared signal `name` of our interface at `path`.
    bool sendSignal(const QDBusConnection& conn, const QString& path, const QString& name,
                    const QJSValue& args, QString* err) const;

    // Every property, encoded (the GetAll body; also what an ObjectManager
    // above this object reports for it). Not wrapped in a QDBusVariant: an
    // a{sv} wraps each value itself.
    bool allProperties(QVariantMap* out, QString* err);

    // What a function of this object is running for: null outside of one, and for a getter
    // that no peer asked for. Set for the length of a scope, since a function can lead to
    // another call of the same object.
    using CallScope = QScopedValueRollback<const QDBusMessage*>;
    const QDBusMessage* current = nullptr;

private:
    QString buildIntrospectXml() const;
    bool readProperty(const Property& p, QVariant* out, QString* err);
    void handleProperties(const QDBusMessage& msg, const QDBusConnection& conn);
    void handleMethod(const QDBusMessage& msg, const QDBusConnection& conn);

    QString                  m_interface;
    QHash<QString, Method>   m_methods;  // keyed by member name
    QHash<QString, Property> m_props;    // keyed by property name
    bool                     m_objectManager;  // answers GetManagedObjects
    SignalTypes              m_signalTypes;
    QString                  m_introspectXml;
    QQmlEngine&              m_engine;
    JsCaller                 m_call;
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

    // The method ended without a throw, or with one (which answers).
    void settle(const JsOutcome& outcome);

    bool answered() const { return m_answered; }

private:
    QDBusMessage    m_call;
    QDBusConnection m_conn;
    QStringList     m_outTypes;
    bool            m_answered = false;
};

// JS handle for one exported object; factory-returned by
// JsDBusConnection::exportObject, never JS-constructible. While registered it is
// a child of the connection, which pins itself; unregister() hands it to the
// script, so that it goes when the script drops it.
class JsDBusObject : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString path READ path CONSTANT)
    Q_PROPERTY(QString interfaceName READ interfaceName CONSTANT)

public:
    // The virtual object is a child of this; it dies after ~JsDBusObject has
    // unregistered it.
    JsDBusObject(JsDBusConnection* owner, const QString& path,
                 const QString& interface,
                 const QList<JsDBusVirtualObject::Method>& methods,
                 const QList<JsDBusVirtualObject::Property>& properties,
                 bool objectManager,
                 const JsDBusVirtualObject::SignalTypes& signalTypes,
                 QQmlEngine& engine);
    ~JsDBusObject() override;          // unregisters if still registered

    Q_INVOKABLE void unregister();     // idempotent
    Q_INVOKABLE bool isRegistered() const { return m_registered; }
    // Emit PropertiesChanged for `names` (all properties when omitted/empty)
    // with their current values; throws TypeError if one fails to encode.
    Q_INVOKABLE void propertiesChanged(const QStringList& names = {});
    // Send the declared signal `name`; `args` as in QDBusInterface.call(). Throws a TypeError
    // for a signal that was not declared and for values that are not of its types.
    Q_INVOKABLE void emitSignal(const QString& name, const QJSValue& args = QJSValue());
    // As QDBusContext::message(): the call one of the functions of this object is running
    // for, null at any other time. An `async` method asks before it returns.
    Q_INVOKABLE QObject* message() const { return JsDBusMessage::forScript(m_vobj->current); }

    QString path() const { return m_path; }
    QString interfaceName() const { return m_interface; }

    bool doRegister();                 // false: the path is taken
    void doUnregister();

    // The registered objects strictly below `root` on the bus of `conn`, whichever
    // DBusConnection of this thread exported them.
    static QList<JsDBusObject*> below(const QString& root, const QDBusConnection& conn);

    // Body of the GetManagedObjects `call`: each of those -> { interface: all properties }.
    static bool managedObjects(const QDBusMessage& call, const QDBusConnection& conn,
                               QVariant* out, QString* err);

private:
    QPointer<JsDBusConnection> m_owner;
    // The bus it was registered on: the owner's `bus` may change.
    QDBusConnection            m_conn;
    JsDBusVirtualObject*       m_vobj;
    QQmlEngine&                m_engine;
    QString                    m_path;
    QString                    m_interface;
    bool                       m_registered = false;
};
