#include "js-le-advertisement.h"

#include "event-tracker.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QJSValue>
#include <QRegularExpression>

thread_local EventTracker* JsLeAdvertisement::s_tracker = nullptr;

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

// Bytes from what QML / JS hands over: an ArrayBuffer (QByteArray), an
// array of byte values, or a hex string (the form the scanner reports).
bool toBytes(const QVariant& in, QByteArray* out, QString* err)
{
    QVariant v = in;
    if (v.metaType() == QMetaType::fromType<QJSValue>())
        v = v.value<QJSValue>().toVariant();
    if (v.metaType() == QMetaType::fromType<QByteArray>()) {
        *out = v.toByteArray();
        return true;
    }
    if (v.metaType() == QMetaType::fromType<QString>()) {
        QString hex = v.toString();
        if (hex.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
            hex = hex.mid(2);
        static const QRegularExpression re(QStringLiteral("^([0-9A-Fa-f]{2})*$"));
        if (!re.match(hex).hasMatch()) {
            *err = QStringLiteral("hex string expected, got \"%1\"").arg(v.toString());
            return false;
        }
        *out = QByteArray::fromHex(hex.toLatin1());
        return true;
    }
    if (v.metaType() == QMetaType::fromType<QVariantMap>()) {
        // A typed array nested in a QVariantMap arrives as { "0": b0, "1": b1, ... }.
        const QVariantMap m = v.toMap();
        QVariantList list;
        for (int i = 0; i < m.size(); ++i) {
            const auto it = m.constFind(QString::number(i));
            if (it == m.cend()) {
                *err = QStringLiteral("expected an ArrayBuffer, a typed array, an array of "
                                      "byte values or a hex string");
                return false;
            }
            list.append(*it);
        }
        v = list;
    }
    if (v.canConvert<QVariantList>()) {
        out->clear();
        for (const QVariant& b : v.toList()) {
            bool ok = false;
            const int n = b.toInt(&ok);
            if (!ok || n < 0 || n > 255 || b.toDouble() != n) {
                *err = QStringLiteral("byte value 0..255 expected, got %1").arg(b.toString());
                return false;
            }
            out->append(char(n));
        }
        return true;
    }
    *err = QStringLiteral("expected an ArrayBuffer, an array of byte values or a hex "
                          "string");
    return false;
}

// a{qv} / a{yv}: integer keys ("65535" from a JS object key, or "0xffff").
template <typename Key>
bool encodeIntKeyed(const QVariantMap& map, uint max, QVariant* out, QString* err)
{
    QDBusArgument arg;
    arg.beginMap(QMetaType::fromType<Key>(), QMetaType::fromType<QDBusVariant>());
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        bool ok = false;
        const uint key = it.key().toUInt(&ok, 0);
        if (!ok || key > max) {
            *err = QStringLiteral("key %1: integer 0..%2 expected").arg(it.key()).arg(max);
            return false;
        }
        QByteArray bytes;
        if (!toBytes(it.value(), &bytes, err)) {
            *err = QStringLiteral("[%1]: %2").arg(it.key(), *err);
            return false;
        }
        arg.beginMapEntry();
        arg << Key(key) << QDBusVariant(bytes);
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
        m_owner->bluezReleased();
        return true;
    }
    return error(QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"),
                 QStringLiteral("Unknown method %1.%2").arg(iface, member));
}

// -----------------------------------------------------------------------------
// Lifetime: retained from register until back to Idle.

void JsLeAdvertisement::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

void JsLeAdvertisement::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}

JsLeAdvertisement::JsLeAdvertisement(QObject* parent)
    : QObject(parent),
      m_path(QStringLiteral("/io/qorejs/leadvertisement%1").arg(nextId++))
{
    m_present.insert(QStringLiteral("Type"));
}

JsLeAdvertisement::~JsLeAdvertisement()
{
    if (m_state == Registering || m_state == Registered) {
        // Fire and forget; BlueZ also drops it when our bus name goes.
        QDBusMessage call = QDBusMessage::createMethodCall(
            QStringLiteral("org.bluez"), QStringLiteral("/org/bluez/") + m_adapter,
            QStringLiteral("org.bluez.LEAdvertisingManager1"),
            QStringLiteral("UnregisterAdvertisement"));
        call << QVariant::fromValue(QDBusObjectPath(m_path));
        connection().send(call);
    }
    unexportObject();
    releaseTracker();
}

void JsLeAdvertisement::classBegin()
{
    m_complete = false;
}

void JsLeAdvertisement::componentComplete()
{
    m_complete = true;
    reconcile();
}

QDBusConnection JsLeAdvertisement::connection() const
{
    const QString bus = m_exported ? m_exportedBus : m_bus;
    return bus == QLatin1String("session") ? QDBusConnection::sessionBus()
                                           : QDBusConnection::systemBus();
}

void JsLeAdvertisement::setActive(bool on)
{
    if (m_active == on)
        return;
    m_active = on;
    emit activeChanged();
    reconcile();
}

void JsLeAdvertisement::setAdapter(const QString& a)
{
    if (m_adapter == a)
        return;
    m_adapter = a;
    emit adapterChanged();
}

void JsLeAdvertisement::setBus(const QString& b)
{
    if (m_bus == b)
        return;
    m_bus = b;
    emit busChanged();
}

// -----------------------------------------------------------------------------
// Advertisement properties: assigning one makes it present.

void JsLeAdvertisement::touch(const char* bluezName)
{
    const QString name = QLatin1String(bluezName);
    m_present.insert(name);
    emit advertisementChanged();
    if (m_state == Idle || m_state == Unregistering)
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
// Registration state machine: `active` is the wish, m_state follows BlueZ.

void JsLeAdvertisement::setState(State s)
{
    const bool wasRegistered = m_state == Registered;
    m_state = s;
    if (s == Idle)
        releaseTracker();
    else
        retainTracker();
    if (wasRegistered != (s == Registered))
        emit registeredChanged();
}

void JsLeAdvertisement::reconcile()
{
    if (!m_complete)
        return;
    if (m_active && m_state == Idle)
        startRegister();
    else if (!m_active && m_state == Registered)
        startUnregister();
}

void JsLeAdvertisement::fail(const QString& message)
{
    m_error = message;
    emit errorOccurred(message);
    if (m_active) {
        m_active = false;
        emit activeChanged();
    }
    reconcile();
}

bool JsLeAdvertisement::exportObject(QString* err)
{
    if (m_exported)
        return true;
    m_exportedBus = m_bus;
    m_exported = true;               // connection() now follows m_exportedBus
    if (!m_object)
        m_object = new JsLeAdvertisementObject(this);
    QDBusConnection conn = connection();
    if (!conn.isConnected()) {
        m_exported = false;
        *err = QStringLiteral("no %1 bus: %2").arg(m_bus, conn.lastError().message());
        return false;
    }
    if (!conn.registerVirtualObject(m_path, m_object, QDBusConnection::SingleNode)) {
        m_exported = false;
        *err = QStringLiteral("cannot export %1 on the %2 bus").arg(m_path, m_bus);
        return false;
    }
    return true;
}

void JsLeAdvertisement::unexportObject()
{
    if (!m_exported)
        return;
    connection().unregisterObject(m_path);
    m_exported = false;
}

void JsLeAdvertisement::startRegister()
{
    QString err = validate();
    if (err.isEmpty() && m_exported && m_exportedBus != m_bus)
        unexportObject();            // bus changed since the last run
    if (!err.isEmpty() || !exportObject(&err)) {
        fail(err);
        return;
    }
    m_error.clear();
    m_dirty.clear();                 // BlueZ reads everything while registering
    setState(Registering);

    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.bluez"), QStringLiteral("/org/bluez/") + m_adapter,
        QStringLiteral("org.bluez.LEAdvertisingManager1"),
        QStringLiteral("RegisterAdvertisement"));
    call << QVariant::fromValue(QDBusObjectPath(m_path)) << QVariantMap();
    // Async on purpose: BlueZ reads our properties back while this call is
    // pending, which a blocking call would deadlock.
    auto* watcher = new QDBusPendingCallWatcher(connection().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher* w) {
                w->deleteLater();
                const QDBusPendingReply<> reply = *w;
                if (reply.isError()) {
                    setState(Idle);
                    fail(QStringLiteral("RegisterAdvertisement: %1: %2")
                             .arg(reply.error().name(), reply.error().message()));
                    return;
                }
                setState(Registered);
                if (!m_dirty.isEmpty())
                    flushChanges();
                reconcile();
            });
}

void JsLeAdvertisement::startUnregister()
{
    setState(Unregistering);
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.bluez"), QStringLiteral("/org/bluez/") + m_adapter,
        QStringLiteral("org.bluez.LEAdvertisingManager1"),
        QStringLiteral("UnregisterAdvertisement"));
    call << QVariant::fromValue(QDBusObjectPath(m_path));
    auto* watcher = new QDBusPendingCallWatcher(connection().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher* w) {
                w->deleteLater();
                const QDBusPendingReply<> reply = *w;
                unexportObject();
                setState(Idle);
                if (reply.isError()) {
                    m_error = QStringLiteral("UnregisterAdvertisement: %1: %2")
                                  .arg(reply.error().name(), reply.error().message());
                    emit errorOccurred(m_error);
                }
                reconcile();         // re-activated meanwhile
            });
}

void JsLeAdvertisement::flushChanges()
{
    m_flushQueued = false;
    if (m_state != Registered || m_dirty.isEmpty())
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
    QDBusMessage sig = QDBusMessage::createSignal(m_path, QLatin1String(kPropertiesIface),
                                                  QStringLiteral("PropertiesChanged"));
    sig << QString::fromLatin1(kIface) << changed << gone;
    connection().send(sig);
}

void JsLeAdvertisement::bluezReleased()
{
    // Called from inside the export's handleMessage: drop it a turn later.
    QMetaObject::invokeMethod(this, [this]() {
        if (m_state == Idle)         // not re-activated meanwhile
            unexportObject();
    }, Qt::QueuedConnection);
    m_dirty.clear();
    setState(Idle);
    if (m_active) {
        m_active = false;
        emit activeChanged();
    }
    emit released();
}
