#include "js-le-advertisement.h"

#include "bluez-util.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

namespace {

const char kIface[] = "org.bluez.LEAdvertisement1";
const char kPropertiesIface[] = "org.freedesktop.DBus.Properties";

// BlueZ LEAdvertisement1 property -> D-Bus type, in introspection order.
struct PropertyType {
    const char* name;
    const char* type;
};
const PropertyType kProperties[] = {
    { "Type", "s" },          { "ServiceUUIDs", "as" },     { "ManufacturerData", "a{qv}" },
    { "SolicitUUIDs", "as" }, { "ServiceData", "a{sv}" },   { "Data", "a{yv}" },
    { "Discoverable", "b" },  { "DiscoverableTimeout", "q" }, { "Includes", "as" },
    { "LocalName", "s" },     { "Appearance", "q" },        { "Duration", "q" },
    { "Timeout", "q" },       { "SecondaryChannel", "s" },  { "MinInterval", "u" },
    { "MaxInterval", "u" },   { "TxPower", "n" },
};

int nextId = 0;

bool toBytes(const QVariant& v, QByteArray* out, QString* err)
{
    return BluezUtil::toBytes(v, BluezUtil::StringBytes::Hex, out, err);
}

// a{qv} / a{yv}: integer keys ("65535" from a JS object key, or "0xffff"). Worked out
// in full first: libdbus leaks a map that was begun and not finished.
template <typename Key>
bool encodeIntKeyed(const QVariantMap& map, uint max, QVariant* out, QString* err)
{
    QMap<Key, QByteArray> entries;
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        bool ok = false;
        const bool hex = it.key().startsWith(QLatin1String("0x"), Qt::CaseInsensitive);
        const uint key = it.key().toUInt(&ok, hex ? 16 : 10);
        if (!ok || key > max) {
            *err = QStringLiteral("key %1: integer 0..%2 expected").arg(it.key()).arg(max);
            return false;
        }
        QByteArray bytes;
        if (!toBytes(it.value(), &bytes, err)) {
            *err = QStringLiteral("[%1]: %2").arg(it.key(), *err);
            return false;
        }
        entries.insert(Key(key), bytes);
    }
    QDBusArgument arg;
    arg.beginMap(QMetaType::fromType<Key>(), QMetaType::fromType<QDBusVariant>());
    for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
        arg.beginMapEntry();
        arg << it.key() << QDBusVariant(it.value());
        arg.endMapEntry();
    }
    arg.endMap();
    *out = QVariant::fromValue(arg);
    return true;
}

bool inRange(int v, int lo, int hi, const char* name, QString* err)
{
    if (v >= lo && v <= hi)
        return true;
    *err = QStringLiteral("%1 must be %2..%3, got %4")
               .arg(QLatin1String(name)).arg(lo).arg(hi).arg(v);
    return false;
}

} // namespace

// -----------------------------------------------------------------------------
// Exported object

JsLeAdvertisementObject::JsLeAdvertisementObject(JsLeAdvertisement* owner)
    : QDBusVirtualObject(owner), m_owner(owner)
{
}

QString JsLeAdvertisementObject::introspect(const QString& path) const
{
    Q_UNUSED(path);
    return m_owner->introspectXml();
}

bool JsLeAdvertisementObject::handleMessage(const QDBusMessage& msg,
                                            const QDBusConnection& conn)
{
    if (msg.type() != QDBusMessage::MethodCallMessage)
        return false;
    const QString iface = msg.interface();
    const QString member = msg.member();
    const QVariantList args = msg.arguments();
    auto error = [&](const QString& name, const QString& text) {
        conn.send(msg.createErrorReply(name, text));
        return true;
    };

    // registerVirtualObject does not answer Introspect for us.
    if (member == QLatin1String("Introspect")
        && (iface.isEmpty() || iface == QLatin1String("org.freedesktop.DBus.Introspectable"))) {
        conn.send(msg.createReply({ QVariant(QStringLiteral("<node>\n") + m_owner->introspectXml()
                                             + QStringLiteral("\n</node>\n")) }));
        return true;
    }
    if (iface == QLatin1String(kPropertiesIface)) {
        const bool ours = !args.isEmpty() && args.at(0).toString() == QLatin1String(kIface);
        QString err;
        if (member == QLatin1String("GetAll") && args.size() == 1) {
            QVariantMap all;   // another interface: empty, not an error
            if (ours && !m_owner->encodeAll(&all, &err))
                return error(QStringLiteral("org.bluez.Error.Failed"), err);
            conn.send(msg.createReply({ QVariant(all) }));
            return true;
        }
        if (member == QLatin1String("Get") && args.size() == 2) {
            QVariant v;
            if (!ours || !m_owner->encodeOne(args.at(1).toString(), &v, &err))
                return error(QStringLiteral("org.freedesktop.DBus.Error.UnknownProperty"),
                             err.isEmpty() ? QStringLiteral("No such property") : err);
            conn.send(msg.createReply({ QVariant::fromValue(QDBusVariant(v)) }));
            return true;
        }
        if (member == QLatin1String("Set") && args.size() == 3) {
            // BlueZ writes back the TX power the controller chose.
            if (!ours || args.at(1).toString() != QLatin1String("TxPower"))
                return error(QStringLiteral("org.freedesktop.DBus.Error.PropertyReadOnly"),
                             QStringLiteral("Only TxPower is writable"));
            m_owner->bluezSetTxPower(args.at(2).value<QDBusVariant>().variant().toInt());
            conn.send(msg.createReply());
            return true;
        }
        return error(QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"),
                     QStringLiteral("Unknown Properties method %1").arg(member));
    }
    if (member == QLatin1String("Release")
        && (iface.isEmpty() || iface == QLatin1String(kIface))) {
        conn.send(msg.createReply());
        m_owner->handleRelease();
        return true;
    }
    return error(QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"),
                 QStringLiteral("Unknown method %1.%2").arg(iface, member));
}

// -----------------------------------------------------------------------------

JsLeAdvertisement::JsLeAdvertisement(QObject* parent)
    : JsBluezObject(parent)
{
    setPath(QStringLiteral("/io/qorejs/leadvertisement%1").arg(nextId++));
    m_present.insert(QStringLiteral("Type"));
}

JsLeAdvertisement::~JsLeAdvertisement()
{
    shutdown();
}

// -----------------------------------------------------------------------------
// Advertisement properties: assigning one makes it present.

void JsLeAdvertisement::touch(const char* bluezName)
{
    const QString name = QLatin1String(bluezName);
    m_present.insert(name);
    emit advertisementChanged();
    if (state() == Idle || state() == Lost || state() == Unregistering)
        return;
    if (!m_dirty.contains(name))
        m_dirty.append(name);
    if (!m_flushQueued) {
        m_flushQueued = true;
        QMetaObject::invokeMethod(this, &JsLeAdvertisement::flushChanges, Qt::QueuedConnection);
    }
}

#define QOREJS_LEADV_SETTER(Setter, Type, member, bluezName) \
    void JsLeAdvertisement::Setter(Type v)                   \
    {                                                        \
        if (member == v && m_present.contains(QLatin1String(bluezName))) \
            return;                                          \
        member = v;                                          \
        touch(bluezName);                                    \
    }

QOREJS_LEADV_SETTER(setType, const QString&, m_type, "Type")
QOREJS_LEADV_SETTER(setServiceUuids, const QStringList&, m_serviceUuids, "ServiceUUIDs")
QOREJS_LEADV_SETTER(setManufacturerData, const QVariantMap&, m_manufacturerData, "ManufacturerData")
QOREJS_LEADV_SETTER(setSolicitUuids, const QStringList&, m_solicitUuids, "SolicitUUIDs")
QOREJS_LEADV_SETTER(setServiceData, const QVariantMap&, m_serviceData, "ServiceData")
QOREJS_LEADV_SETTER(setData, const QVariantMap&, m_data, "Data")
QOREJS_LEADV_SETTER(setDiscoverable, bool, m_discoverable, "Discoverable")
QOREJS_LEADV_SETTER(setDiscoverableTimeout, int, m_discoverableTimeout, "DiscoverableTimeout")
QOREJS_LEADV_SETTER(setIncludes, const QStringList&, m_includes, "Includes")
QOREJS_LEADV_SETTER(setLocalName, const QString&, m_localName, "LocalName")
QOREJS_LEADV_SETTER(setAppearance, int, m_appearance, "Appearance")
QOREJS_LEADV_SETTER(setDuration, int, m_duration, "Duration")
QOREJS_LEADV_SETTER(setTimeout, int, m_timeout, "Timeout")
QOREJS_LEADV_SETTER(setSecondaryChannel, const QString&, m_secondaryChannel, "SecondaryChannel")
QOREJS_LEADV_SETTER(setMinInterval, int, m_minInterval, "MinInterval")
QOREJS_LEADV_SETTER(setMaxInterval, int, m_maxInterval, "MaxInterval")
QOREJS_LEADV_SETTER(setTxPower, int, m_txPower, "TxPower")

#undef QOREJS_LEADV_SETTER

void JsLeAdvertisement::bluezSetTxPower(int v)
{
    if (m_txPower == v)
        return;
    m_txPower = v;   // BlueZ's own write-back: not sent back to it
    emit advertisementChanged();
}

// Assigned, and not an empty string: `secondaryChannel: legacy ? "" : "Coded"`
// must be able to mean "absent".
bool JsLeAdvertisement::isPresent(const QString& name) const
{
    if (!m_present.contains(name))
        return false;
    if (name == QLatin1String("SecondaryChannel"))
        return !m_secondaryChannel.isEmpty();
    if (name == QLatin1String("LocalName"))
        return !m_localName.isEmpty();
    return true;
}

bool JsLeAdvertisement::encodeOne(const QString& name, QVariant* out, QString* err) const
{
    if (!isPresent(name)) {
        *err = QStringLiteral("No property %1").arg(name);
        return false;
    }
    if (name == QLatin1String("Type")) { *out = m_type; return true; }
    if (name == QLatin1String("ServiceUUIDs")) { *out = m_serviceUuids; return true; }
    if (name == QLatin1String("SolicitUUIDs")) { *out = m_solicitUuids; return true; }
    if (name == QLatin1String("Includes")) { *out = m_includes; return true; }
    if (name == QLatin1String("LocalName")) { *out = m_localName; return true; }
    if (name == QLatin1String("SecondaryChannel")) { *out = m_secondaryChannel; return true; }
    if (name == QLatin1String("Discoverable")) { *out = m_discoverable; return true; }
    if (name == QLatin1String("ManufacturerData")) {
        if (encodeIntKeyed<quint16>(m_manufacturerData, 0xffff, out, err))
            return true;
        *err = QStringLiteral("manufacturerData: ") + *err;
        return false;
    }
    if (name == QLatin1String("Data")) {
        if (encodeIntKeyed<uchar>(m_data, 0xff, out, err))
            return true;
        *err = QStringLiteral("data: ") + *err;
        return false;
    }
    if (name == QLatin1String("ServiceData")) {
        // a{sv}: a QVariantMap wraps each value in a variant itself.
        QVariantMap enc;
        for (auto it = m_serviceData.cbegin(); it != m_serviceData.cend(); ++it) {
            QByteArray bytes;
            if (!toBytes(it.value(), &bytes, err)) {
                *err = QStringLiteral("serviceData[%1]: %2").arg(it.key(), *err);
                return false;
            }
            enc.insert(it.key(), bytes);
        }
        *out = enc;
        return true;
    }
    auto u16 = [&](int v, const char* what) {
        if (!inRange(v, 0, 0xffff, what, err))
            return false;
        *out = QVariant::fromValue(quint16(v));
        return true;
    };
    if (name == QLatin1String("DiscoverableTimeout"))
        return u16(m_discoverableTimeout, "discoverableTimeout");
    if (name == QLatin1String("Appearance")) return u16(m_appearance, "appearance");
    if (name == QLatin1String("Duration")) return u16(m_duration, "duration");
    if (name == QLatin1String("Timeout")) return u16(m_timeout, "timeout");
    if (name == QLatin1String("MinInterval") || name == QLatin1String("MaxInterval")) {
        const int v = name == QLatin1String("MinInterval") ? m_minInterval : m_maxInterval;
        if (!inRange(v, 0, 0x7fffffff, name == QLatin1String("MinInterval")
                                         ? "minInterval" : "maxInterval", err))
            return false;
        *out = QVariant::fromValue(quint32(v));
        return true;
    }
    if (name == QLatin1String("TxPower")) {
        if (!inRange(m_txPower, -127, 20, "txPower", err))
            return false;
        *out = QVariant::fromValue(qint16(m_txPower));
        return true;
    }
    *err = QStringLiteral("No property %1").arg(name);
    return false;
}

bool JsLeAdvertisement::encodeAll(QVariantMap* out, QString* err) const
{
    out->clear();
    for (const PropertyType& p : kProperties) {
        const QString name = QLatin1String(p.name);
        if (!isPresent(name))
            continue;
        QVariant v;
        if (!encodeOne(name, &v, err))
            return false;
        out->insert(name, v);
    }
    return true;
}

QString JsLeAdvertisement::introspectXml() const
{
    QString xml = QStringLiteral("<interface name=\"%1\">"
                                 "<method name=\"Release\"/>").arg(QLatin1String(kIface));
    for (const PropertyType& p : kProperties) {
        if (!isPresent(QLatin1String(p.name)))
            continue;
        xml += QStringLiteral("<property name=\"%1\" type=\"%2\" access=\"%3\"/>")
                   .arg(QLatin1String(p.name), QLatin1String(p.type),
                        qstrcmp(p.name, "TxPower") == 0 ? QStringLiteral("readwrite")
                                                        : QStringLiteral("read"));
    }
    xml += QStringLiteral(
        "</interface>"
        "<interface name=\"org.freedesktop.DBus.Introspectable\">"
        "<method name=\"Introspect\"><arg type=\"s\" direction=\"out\"/></method>"
        "</interface>"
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

// Combinations BlueZ / the kernel accept but that do not work (see header).
QString JsLeAdvertisement::validate() const
{
    if (m_type != QLatin1String("broadcast") && m_type != QLatin1String("peripheral"))
        return QStringLiteral("type must be \"broadcast\" or \"peripheral\", got \"%1\"")
            .arg(m_type);
    const bool extended = isPresent(QStringLiteral("SecondaryChannel"));
    if (extended && m_secondaryChannel != QLatin1String("1M")
        && m_secondaryChannel != QLatin1String("2M")
        && m_secondaryChannel != QLatin1String("Coded"))
        return QStringLiteral("secondaryChannel must be \"1M\", \"2M\" or \"Coded\", got \"%1\"")
            .arg(m_secondaryChannel);
    const bool named = isPresent(QStringLiteral("LocalName"))
        || m_includes.contains(QStringLiteral("local-name"));
    if (extended && named)
        return QStringLiteral(
            "an extended advertisement (secondaryChannel) with localName / \"local-name\" "
            "becomes scannable: BlueZ moves the name to a scan response that LE Coded "
            "scanners never request. Carry the payload in manufacturerData / serviceData.");
    if (m_present.contains(QStringLiteral("MinInterval"))
        && m_present.contains(QStringLiteral("MaxInterval")) && m_minInterval > m_maxInterval)
        return QStringLiteral("minInterval %1 exceeds maxInterval %2")
            .arg(m_minInterval).arg(m_maxInterval);
    QVariantMap probe;
    QString err;
    if (!encodeAll(&probe, &err))
        return err;
    return QString();
}

// -----------------------------------------------------------------------------
// JsBluezObject hooks

bool JsLeAdvertisement::exportObjects(QString* err)
{
    if (!m_object)
        m_object = new JsLeAdvertisementObject(this);
    if (!connection().registerVirtualObject(path(), m_object, QDBusConnection::SingleNode)) {
        *err = QStringLiteral("cannot export %1 on the %2 bus").arg(path(), bus());
        return false;
    }
    return true;
}

void JsLeAdvertisement::unexportObjects()
{
    connection().unregisterObject(path());
}

QList<QDBusMessage> JsLeAdvertisement::registerCalls() const
{
    QDBusMessage call = managerCall(adapterPath(),
                                    QStringLiteral("org.bluez.LEAdvertisingManager1"),
                                    QStringLiteral("RegisterAdvertisement"));
    call << QVariant::fromValue(QDBusObjectPath(path())) << QVariantMap();
    return { call };
}

QDBusMessage JsLeAdvertisement::unregisterCall() const
{
    QDBusMessage call = managerCall(adapterPath(),
                                    QStringLiteral("org.bluez.LEAdvertisingManager1"),
                                    QStringLiteral("UnregisterAdvertisement"));
    call << QVariant::fromValue(QDBusObjectPath(path()));
    return call;
}

// BlueZ reads everything while registering; what changed meanwhile goes out
// once it accepted the advertisement.
void JsLeAdvertisement::stateChanged()
{
    if (state() == Registered && !m_dirty.isEmpty())
        flushChanges();
    else if (state() != Registered)
        m_dirty.clear();
}

void JsLeAdvertisement::flushChanges()
{
    m_flushQueued = false;
    if (state() != Registered || m_dirty.isEmpty())
        return;                      // Registering: sent once BlueZ accepted it
    const QString err = validate();
    if (!err.isEmpty()) {
        m_dirty.clear();
        fail(err);
        return;
    }
    // a{sv}: bare values (a QVariantMap wraps each in a variant itself).
    QVariantMap changed;
    QStringList gone;
    QString encErr;
    for (const QString& n : std::as_const(m_dirty)) {
        if (!isPresent(n)) {
            gone.append(n);
            continue;
        }
        QVariant v;
        if (!encodeOne(n, &v, &encErr)) {
            m_dirty.clear();
            fail(encErr);
            return;
        }
        changed.insert(n, v);
    }
    m_dirty.clear();
    QDBusMessage sig = QDBusMessage::createSignal(path(), QLatin1String(kPropertiesIface),
                                                  QStringLiteral("PropertiesChanged"));
    sig << QString::fromLatin1(kIface) << changed << gone;
    connection().send(sig);
}

void JsLeAdvertisement::handleRelease()
{
    m_dirty.clear();
    bluezReleased();
}
