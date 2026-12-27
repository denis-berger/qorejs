#pragma once

#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QQmlListProperty>
#include <QQmlParserStatus>
#include <QtQmlIntegration>

class JsDBusConnection;

// Declarative QML face of the service-side export. These are plain value
// holders + a parser-status driver; all dispatch/lifetime lives in
// JsDBusConnection/JsDBusVirtualObject. Under `import Qore.DBus`
// (versionless):
//
//   DBusConnection {
//       bus: "system"
//       DBusObject {
//           path: "/dendrite/agent"
//           interfaceName: "org.bluez.Agent1"
//           DBusMethod {
//               name: "RequestPasskey"
//               inSignature: "o"
//               outSignature: "u"
//               call: function(dev) { return passkey.text }
//           }
//       }
//   }
//
// Children complete before parents in QML, so each DBusObject registers
// itself (and its DBusMethod children) in componentComplete, with the values of that
// moment: a later change of `path` or `interfaceName` only warns; registration
// failures are qWarnings, not throws (quirk #28 — a throwError during
// componentComplete wedges V4 dispatch).

// One declared method: name + signatures + the JS function to dispatch to.
// `call` is a real child object property (not an attached type), so the
// quirk-#34 forwarding limit does not apply.
class JsDBusMethod : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(DBusMethod)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QString inSignature READ inSignature WRITE setInSignature NOTIFY inSignatureChanged)
    Q_PROPERTY(QString outSignature READ outSignature WRITE setOutSignature NOTIFY outSignatureChanged)
    Q_PROPERTY(QJSValue call READ call WRITE setCall NOTIFY callChanged)

public:
    explicit JsDBusMethod(QObject* parent = nullptr);

    QString name() const { return m_name; }
    void setName(const QString& n);
    QString inSignature() const { return m_inSig; }
    void setInSignature(const QString& s);
    QString outSignature() const { return m_outSig; }
    void setOutSignature(const QString& s);
    QJSValue call() const { return m_call; }
    void setCall(const QJSValue& c);

signals:
    void nameChanged();
    void inSignatureChanged();
    void outSignatureChanged();
    void callChanged();

private:
    QString  m_name;
    QString  m_inSig;
    QString  m_outSig;
    QJSValue m_call;
};

// One exported object at one path. Registers on the owning DBusConnection
// (found by walking the QObject parent chain) at componentComplete.
class JsDBusObjectQml : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_NAMED_ELEMENT(DBusObject)
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QString interfaceName READ interfaceName WRITE setInterfaceName
                       NOTIFY interfaceNameChanged)
    Q_PROPERTY(bool registered READ isRegistered NOTIFY registeredChanged)
    Q_PROPERTY(QQmlListProperty<JsDBusMethod> methods READ methods)
    Q_CLASSINFO("DefaultProperty", "methods")

public:
    explicit JsDBusObjectQml(QObject* parent = nullptr);
    ~JsDBusObjectQml() override;

    Q_INVOKABLE void unregister();
    // The call one of the methods is running for (JsDBusObject::message()).
    Q_INVOKABLE QObject* message() const;

    QString path() const { return m_path; }
    void setPath(const QString& p);
    QString interfaceName() const { return m_interface; }
    void setInterfaceName(const QString& i);
    bool isRegistered() const { return m_registered; }
    QQmlListProperty<JsDBusMethod> methods();

signals:
    void pathChanged();
    void interfaceNameChanged();
    void registeredChanged();

protected:
    void classBegin() override {}
    void componentComplete() override;

private:
    void appendMethod(JsDBusMethod* m);
    void warnIfRegistered(const char* property) const;

    QString m_path;
    QString m_interface;
    bool m_registered = false;
    QList<JsDBusMethod*> m_methods;
    // JsDBusObject (opaque here); owned by the connection, which may go first.
    QPointer<QObject> m_handle;

    friend class JsDBusConnection;
};
