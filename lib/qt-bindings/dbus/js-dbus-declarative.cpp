#include "js-dbus-declarative.h"

#include "js-dbus-connection.h"
#include "js-dbus-object.h"

#include <QDebug>

// -----------------------------------------------------------------------------
// JsDBusMethod

JsDBusMethod::JsDBusMethod(QObject* parent)
    : QObject(parent)
{
}

void JsDBusMethod::setName(const QString& n)
{
    if (m_name == n)
        return;
    m_name = n;
    emit nameChanged();
}

void JsDBusMethod::setInSignature(const QString& s)
{
    if (m_inSig == s)
        return;
    m_inSig = s;
    emit inSignatureChanged();
}

void JsDBusMethod::setOutSignature(const QString& s)
{
    if (m_outSig == s)
        return;
    m_outSig = s;
    emit outSignatureChanged();
}

void JsDBusMethod::setCall(const QJSValue& c)
{
    m_call = c;
    emit callChanged();
}

// -----------------------------------------------------------------------------
// JsDBusObjectQml

JsDBusObjectQml::JsDBusObjectQml(QObject* parent)
    : QObject(parent)
{
}

JsDBusObjectQml::~JsDBusObjectQml()
{
    unregister();
}

void JsDBusObjectQml::unregister()
{
    if (!m_registered)
        return;
    m_registered = false;
    if (auto* handle = static_cast<JsDBusObject*>(m_handle.data())) {
        handle->doUnregister();
        handle->deleteLater();      // one of its methods may be running
    }
    m_handle = nullptr;
    emit registeredChanged();
}

QObject* JsDBusObjectQml::message() const
{
    const auto* handle = static_cast<const JsDBusObject*>(m_handle.data());
    return handle ? handle->message() : nullptr;
}

void JsDBusObjectQml::warnIfRegistered(const char* property) const
{
    if (m_registered)
        qWarning("DBusObject: a new %s has no effect, the object is registered", property);
}

void JsDBusObjectQml::setPath(const QString& p)
{
    if (m_path == p)
        return;
    m_path = p;
    warnIfRegistered("path");
    emit pathChanged();
}

void JsDBusObjectQml::setInterfaceName(const QString& i)
{
    if (m_interface == i)
        return;
    m_interface = i;
    warnIfRegistered("interfaceName");
    emit interfaceNameChanged();
}

void JsDBusObjectQml::appendMethod(JsDBusMethod* m)
{
    m_methods.append(m);
}

QQmlListProperty<JsDBusMethod> JsDBusObjectQml::methods()
{
    return QQmlListProperty<JsDBusMethod>(
        this, this,
        [](QQmlListProperty<JsDBusMethod>* list, JsDBusMethod* m) {
            // See JsDBusConnection::objects: no setParent mid-creation.
            static_cast<JsDBusObjectQml*>(list->data)->appendMethod(m);
        },
        [](QQmlListProperty<JsDBusMethod>* list) -> qsizetype {
            return static_cast<JsDBusObjectQml*>(list->data)->m_methods.size();
        },
        [](QQmlListProperty<JsDBusMethod>* list, qsizetype i) -> JsDBusMethod* {
            return static_cast<JsDBusObjectQml*>(list->data)->m_methods.at(i);
        },
        [](QQmlListProperty<JsDBusMethod>* list) {
            static_cast<JsDBusObjectQml*>(list->data)->m_methods.clear();
        });
}

void JsDBusObjectQml::componentComplete()
{
    // Resolve the owning DBusConnection by parent chain.
    JsDBusConnection* conn = nullptr;
    for (QObject* p = parent(); p && !conn; p = p->parent())
        conn = qobject_cast<JsDBusConnection*>(p);
    if (!conn) {
        qWarning() << "DBusObject" << m_path
                   << "must live inside a DBusConnection; not registered";
        return;
    }

    QList<JsDBusVirtualObject::Method> methods;
    for (JsDBusMethod* m : std::as_const(m_methods)) {
        JsDBusVirtualObject::Method entry;
        entry.name = m->name();
        entry.inSig = m->inSignature();
        entry.outSig = m->outSignature();
        entry.call = m->call();
        methods.append(entry);
    }

    QString errMsg;
    m_handle = conn->registerExport(m_path, m_interface, methods, &errMsg);
    if (!m_handle) {
        qWarning() << "DBusObject" << m_path << "registration failed:" << errMsg;
        return;
    }

    m_registered = true;
    emit registeredChanged();
}
