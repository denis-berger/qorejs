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

// The object as D-Bus sees it; scripts get a JsDBusObject. It calls the function a script declared
// for a method, encodes what that returns, and answers org.freedesktop.DBus.Properties and
// Introspect. A plain QObject, so quirk #19 does not forbid the subclass.
class JsDBusVirtualObject : public QDBusVirtualObject {
public:
    struct Method {
        QString  name;    // D-Bus member name, e.g. "RequestPasskey"
        QString  inSig;   // e.g. "oa{sv}", one complete type per argument
        QString  outSig;  // e.g. "ay", one complete type per return value
        QJSValue call;    // gets the decoded arguments
        bool     async = false;  // `call` gets a JsDBusPendingReply too, and answers with that
    };

    struct Property {
        QString  name;    // D-Bus property name, e.g. "Type"
        QString  type;    // one complete D-Bus type, e.g. "s" or "a{qv}"
        QJSValue get;     // function, or
        QJSValue value;   // a constant
        QJSValue set;     // function; without it the property is read-only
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

    // PropertiesChanged with the current values of `names`, of all if that is empty.
    bool emitPropertiesChanged(const QDBusConnection& conn, const QString& path,
                               const QStringList& names, QString* err);

    bool sendSignal(const QDBusConnection& conn, const QString& path, const QString& name,
                    const QJSValue& args, QString* err) const;

    // Every property, encoded, for GetAll and for an ObjectManager above. Bare values: an a{sv}
    // wraps each itself.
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

// The last argument of an `async: true` method. resolve(value) answers like a return,
// reject(name, message) with an error. The first answer wins. It belongs to the script; dropped
// without an answer it replies io.qorejs.Error.NoReply, so that the caller does not wait.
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

// What exportObject() returns. While it is registered it is a child of the connection, which pins
// itself; unregister() hands it to the script, so that it goes when the script drops it.
class JsDBusObject : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString path READ path CONSTANT)
    Q_PROPERTY(QString interfaceName READ interfaceName CONSTANT)

public:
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
    // PropertiesChanged for `names`, for all without. A TypeError if a value has not its type.
    Q_INVOKABLE void propertiesChanged(const QStringList& names = {});
    // `args` as in QDBusInterface.call(). A TypeError for a signal that was not declared and for
    // values that are not of its types.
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

    // What GetManagedObjects answers: for each of those { interface: all properties }.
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
