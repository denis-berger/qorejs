#include "js-gatt-server.h"

#include "bluez-util.h"
#include "js-gatt-elements.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusObjectPath>

namespace {

const char kPropertiesIface[] = "org.freedesktop.DBus.Properties";
const char kObjectManagerIface[] = "org.freedesktop.DBus.ObjectManager";

using InterfaceMap = QMap<QString, QVariantMap>;
using ManagedObjects = QMap<QDBusObjectPath, InterfaceMap>;

int nextId = 0;

void registerTypes()
{
    static bool done = false;
    if (done)
        return;
    qDBusRegisterMetaType<InterfaceMap>();
    qDBusRegisterMetaType<ManagedObjects>();
    done = true;
}

// The interface and properties of one exported tree object.
bool describe(QObject* o, QString* iface, QVariantMap* props)
{
    if (auto* a = qobject_cast<JsGattAttribute*>(o)) {
        *iface = a->interfaceName();
        *props = a->dbusProperties();
        return true;
    }
    if (auto* s = qobject_cast<JsGattService*>(o)) {
        *iface = QStringLiteral("org.bluez.GattService1");
        *props = s->dbusProperties();
        return true;
    }
    return false;
}

QDBusMessage errorReply(const QDBusMessage& msg, const QString& name, const QString& text)
{
    return msg.createErrorReply(name, text);
}

} // namespace

// -----------------------------------------------------------------------------
// Exported object

JsGattServerObject::JsGattServerObject(JsGattServer* owner)
    : QDBusVirtualObject(owner), m_owner(owner)
{
}

QString JsGattServerObject::introspect(const QString& path) const
{
    return m_owner->introspectXml(path);
}

bool JsGattServerObject::handleMessage(const QDBusMessage& msg, const QDBusConnection& conn)
{
    if (msg.type() != QDBusMessage::MethodCallMessage)
        return false;
    const QString path = msg.path();
    const QString iface = msg.interface();
    const QString member = msg.member();
    const QVariantList args = msg.arguments();

    // registerVirtualObject does not answer Introspect for us.
    if (member == QLatin1String("Introspect")
        && (iface.isEmpty() || iface == QLatin1String("org.freedesktop.DBus.Introspectable"))) {
        conn.send(msg.createReply({ QVariant(QStringLiteral("<node>\n")
                                             + m_owner->introspectXml(path)
                                             + QStringLiteral("\n</node>\n")) }));
        return true;
    }
    if (m_owner->isRoot(path)) {
        if (iface == QLatin1String(kObjectManagerIface)
            && member == QLatin1String("GetManagedObjects")) {
            conn.send(msg.createReply({ m_owner->managedObjects() }));
            return true;
        }
        conn.send(errorReply(msg, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"),
                             QStringLiteral("Unknown method %1.%2").arg(iface, member)));
        return true;
    }
    QObject* target = m_owner->objectAt(path);
    QString ownIface;
    QVariantMap props;
    if (!target || !describe(target, &ownIface, &props)) {
        conn.send(errorReply(msg, QStringLiteral("org.freedesktop.DBus.Error.UnknownObject"),
                             QStringLiteral("No object at %1").arg(path)));
        return true;
    }
    if (iface == QLatin1String(kPropertiesIface)) {
        const QString which = args.isEmpty() ? QString() : args.at(0).toString();
        if (member == QLatin1String("GetAll") && args.size() == 1) {
            conn.send(msg.createReply({ QVariant(which == ownIface ? props : QVariantMap()) }));
            return true;
        }
        if (member == QLatin1String("Get") && args.size() == 2) {
            const QString name = args.at(1).toString();
            if (which != ownIface || !props.contains(name)) {
                conn.send(errorReply(msg,
                                     QStringLiteral("org.freedesktop.DBus.Error.UnknownProperty"),
                                     QStringLiteral("No property %1").arg(name)));
                return true;
            }
            conn.send(msg.createReply({ QVariant::fromValue(QDBusVariant(props.value(name))) }));
            return true;
        }
        conn.send(errorReply(msg, QStringLiteral("org.freedesktop.DBus.Error.PropertyReadOnly"),
                             QStringLiteral("Properties are read-only")));
        return true;
    }
    if (auto* attr = qobject_cast<JsGattAttribute*>(target);
        attr && (iface.isEmpty() || iface == ownIface))
        return attr->handleCall(msg, conn);
    conn.send(errorReply(msg, QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"),
                         QStringLiteral("Unknown method %1.%2 on %3").arg(iface, member, path)));
    return true;
}

// -----------------------------------------------------------------------------

JsGattServer::JsGattServer(QObject* parent)
    : JsBluezObject(parent)
{
    registerTypes();
    setPath(QStringLiteral("/io/qorejs/gattserver%1").arg(nextId++));
}

JsGattServer::~JsGattServer()
{
    shutdown();
}

QQmlListProperty<JsGattService> JsGattServer::services()
{
    return QQmlListProperty<JsGattService>(this, &m_services);
}

void JsGattServer::addService(JsGattService* service)
{
    if (!service || m_services.contains(service))
        return;
    m_services.append(service);
    // A child made with `new` from JS is JavaScript-owned: without a parent
    // the GC deletes it while the tree still points at it. A QML child is
    // already parented by its document.
    if (!service->parent())
        service->setParent(this);
    connect(service, &QObject::destroyed, this, [this, service] { m_services.removeAll(service); });
}

QString JsGattServer::bluezService() const
{
    // Tests fake BlueZ's signals on the session bus from another sender.
    return bus() == QLatin1String("session") ? QString() : QStringLiteral("org.bluez");
}

QString JsGattServer::validate() const
{
    if (m_services.isEmpty())
        return QStringLiteral("GattServer: no services");
    for (JsGattService* s : m_services) {
        if (BluezUtil::fullUuid(s->uuid()).isEmpty())
            return QStringLiteral("GattService: '%1' is not a UUID").arg(s->uuid());
        for (JsGattCharacteristic* c : s->characteristicList()) {
            if (BluezUtil::fullUuid(c->uuid()).isEmpty())
                return QStringLiteral("GattCharacteristic: '%1' is not a UUID").arg(c->uuid());
            if (c->flags().isEmpty())
                return QStringLiteral("GattCharacteristic %1: no flags").arg(c->uuid());
            for (JsGattDescriptor* d : c->descriptorList()) {
                if (BluezUtil::fullUuid(d->uuid()).isEmpty())
                    return QStringLiteral("GattDescriptor: '%1' is not a UUID").arg(d->uuid());
            }
        }
    }
    return QString();
}

bool JsGattServer::exportObjects(QString* err)
{
    QDBusConnection conn = connection();
    m_byPath.clear();
    for (int si = 0; si < m_services.size(); ++si) {
        JsGattService* s = m_services.at(si);
        s->setPath(path() + QStringLiteral("/service%1").arg(si));
        m_byPath.insert(s->path(), s);
        const auto& chars = s->characteristicList();
        for (int ci = 0; ci < chars.size(); ++ci) {
            JsGattCharacteristic* c = chars.at(ci);
            c->setService(s);
            c->attach(s->path() + QStringLiteral("/char%1").arg(ci), conn);
            m_byPath.insert(c->path(), c);
            const auto& descs = c->descriptorList();
            for (int di = 0; di < descs.size(); ++di) {
                JsGattDescriptor* d = descs.at(di);
                d->setCharacteristic(c);
                d->attach(c->path() + QStringLiteral("/desc%1").arg(di), conn);
                m_byPath.insert(d->path(), d);
            }
        }
    }
    if (!m_object)
        m_object = new JsGattServerObject(this);
    if (!conn.registerVirtualObject(path(), m_object, QDBusConnection::SubPath)) {
        *err = QStringLiteral("cannot export %1 on the %2 bus").arg(path(), bus());
        unexportObjects();
        return false;
    }
    conn.connect(bluezService(), QString(), QLatin1String(kPropertiesIface),
                 QStringLiteral("PropertiesChanged"), this,
                 SLOT(onPropertiesChanged(QDBusMessage)));
    conn.connect(bluezService(), QStringLiteral("/"), QLatin1String(kObjectManagerIface),
                 QStringLiteral("InterfacesAdded"), this,
                 SLOT(onInterfacesAdded(QDBusMessage)));
    return true;
}

void JsGattServer::unexportObjects()
{
    QDBusConnection conn = connection();
    conn.disconnect(bluezService(), QString(), QLatin1String(kPropertiesIface),
                    QStringLiteral("PropertiesChanged"), this,
                    SLOT(onPropertiesChanged(QDBusMessage)));
    conn.disconnect(bluezService(), QStringLiteral("/"), QLatin1String(kObjectManagerIface),
                    QStringLiteral("InterfacesAdded"), this,
                    SLOT(onInterfacesAdded(QDBusMessage)));
    conn.unregisterObject(path(), QDBusConnection::UnregisterTree);
    for (JsGattService* s : std::as_const(m_services))
        for (JsGattCharacteristic* c : s->characteristicList())
            c->detachTree();
    m_byPath.clear();
    if (!m_connections.isEmpty()) {
        m_connections.clear();
        emit connectionsChanged();
    }
}

QList<QDBusMessage> JsGattServer::registerCalls() const
{
    QDBusMessage call = managerCall(QStringLiteral("/org/bluez/") + adapter(),
                                    QStringLiteral("org.bluez.GattManager1"),
                                    QStringLiteral("RegisterApplication"));
    call << QVariant::fromValue(QDBusObjectPath(path())) << QVariantMap();
    return { call };
}

QDBusMessage JsGattServer::unregisterCall() const
{
    QDBusMessage call = managerCall(QStringLiteral("/org/bluez/") + adapter(),
                                    QStringLiteral("org.bluez.GattManager1"),
                                    QStringLiteral("UnregisterApplication"));
    call << QVariant::fromValue(QDBusObjectPath(path()));
    return call;
}

QVariant JsGattServer::managedObjects() const
{
    ManagedObjects all;
    for (auto it = m_byPath.cbegin(); it != m_byPath.cend(); ++it) {
        QString iface;
        QVariantMap props;
        if (describe(it.value(), &iface, &props))
            all.insert(QDBusObjectPath(it.key()), InterfaceMap { { iface, props } });
    }
    return QVariant::fromValue(all);
}

QString JsGattServer::introspectXml(const QString& at) const
{
    QString xml;
    QString iface;
    QVariantMap props;
    if (isRoot(at)) {
        xml = QStringLiteral(
            "<interface name=\"org.freedesktop.DBus.ObjectManager\">"
            "<method name=\"GetManagedObjects\">"
            "<arg type=\"a{oa{sa{sv}}}\" direction=\"out\"/></method>"
            "<signal name=\"InterfacesAdded\"><arg type=\"o\"/><arg type=\"a{sa{sv}}\"/></signal>"
            "<signal name=\"InterfacesRemoved\"><arg type=\"o\"/><arg type=\"as\"/></signal>"
            "</interface>");
    } else if (QObject* o = objectAt(at); o && describe(o, &iface, &props)) {
        xml = QStringLiteral("<interface name=\"%1\">").arg(iface);
        if (qobject_cast<JsGattAttribute*>(o))
            xml += QStringLiteral(
                "<method name=\"ReadValue\"><arg type=\"a{sv}\" direction=\"in\"/>"
                "<arg type=\"ay\" direction=\"out\"/></method>"
                "<method name=\"WriteValue\"><arg type=\"ay\" direction=\"in\"/>"
                "<arg type=\"a{sv}\" direction=\"in\"/></method>");
        if (qobject_cast<JsGattCharacteristic*>(o))
            xml += QStringLiteral("<method name=\"StartNotify\"/><method name=\"StopNotify\"/>");
        xml += QStringLiteral("</interface>");
    }
    // Child nodes, one level down.
    const QString prefix = at + QLatin1Char('/');
    QSet<QString> children;
    for (auto it = m_byPath.cbegin(); it != m_byPath.cend(); ++it) {
        if (it.key().startsWith(prefix))
            children.insert(it.key().mid(prefix.size()).section(QLatin1Char('/'), 0, 0));
    }
    for (const QString& c : children)
        xml += QStringLiteral("<node name=\"%1\"/>").arg(c);
    return xml;
}

// -----------------------------------------------------------------------------
// Connections: Device1.Connected on this adapter.

void JsGattServer::report(const QString& devicePath, bool connected)
{
    const QString prefix = QStringLiteral("/org/bluez/") + adapter() + QStringLiteral("/dev_");
    if (!devicePath.startsWith(prefix) || devicePath.indexOf(QLatin1Char('/'), prefix.size()) >= 0)
        return;
    const QString address = BluezUtil::addressOf(devicePath);
    if (address.isEmpty() || m_connections.contains(address) == connected)
        return;
    if (connected)
        m_connections.append(address);
    else
        m_connections.removeAll(address);
    emit connectionsChanged();
    emit connectionChanged(address, connected);
}

void JsGattServer::onPropertiesChanged(const QDBusMessage& msg)
{
    const QVariantList args = msg.arguments();
    if (args.size() < 2 || args.at(0).toString() != QLatin1String("org.bluez.Device1"))
        return;
    QVariantMap changed = args.at(1).toMap();
    if (args.at(1).metaType() == QMetaType::fromType<QDBusArgument>())
        changed = qdbus_cast<QVariantMap>(args.at(1).value<QDBusArgument>());
    const auto it = changed.constFind(QStringLiteral("Connected"));
    if (it != changed.cend())
        report(msg.path(), it->toBool());
}

// A central with a fresh random address (every phone) has no device object
// yet: BlueZ creates it already connected.
void JsGattServer::onInterfacesAdded(const QDBusMessage& msg)
{
    const QVariantList args = msg.arguments();
    if (args.size() < 2)
        return;
    const QString devicePath = args.at(0).value<QDBusObjectPath>().path();
    InterfaceMap ifaces;
    if (args.at(1).metaType() == QMetaType::fromType<QDBusArgument>())
        args.at(1).value<QDBusArgument>() >> ifaces;
    const auto dev = ifaces.constFind(QStringLiteral("org.bluez.Device1"));
    if (dev != ifaces.cend() && dev->value(QStringLiteral("Connected")).toBool())
        report(devicePath, true);
}
