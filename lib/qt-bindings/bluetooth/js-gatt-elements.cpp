#include "js-gatt-elements.h"

#include "bluez-util.h"
#include "js-bluez-request.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QPointer>

namespace {

const char kPropertiesIface[] = "org.freedesktop.DBus.Properties";

// a{sv} options: QtDBus hands a top-level a{sv} over as a QVariantMap, but
// be lenient about a raw QDBusArgument.
QVariantMap optionsOf(const QVariant& v)
{
    if (v.metaType() == QMetaType::fromType<QDBusArgument>())
        return qdbus_cast<QVariantMap>(v.value<QDBusArgument>());
    return v.toMap();
}

QDBusMessage error(const QDBusMessage& msg, const char* name, const QString& text)
{
    return msg.createErrorReply(QStringLiteral("org.bluez.Error.") + QLatin1String(name), text);
}

} // namespace

// -----------------------------------------------------------------------------
// JsGattAttribute

void JsGattAttribute::setUuid(const QString& u)
{
    if (m_uuid == u)
        return;
    m_uuid = u;
    emit uuidChanged();
}

void JsGattAttribute::setFlags(const QStringList& f)
{
    if (m_flags == f)
        return;
    m_flags = f;
    emit flagsChanged();
}

void JsGattAttribute::setValue(const QVariant& v)
{
    QByteArray bytes;
    QString err;
    if (!BluezUtil::toBytes(v, BluezUtil::StringBytes::Utf8, &bytes, &err)) {
        qWarning("%s %s: value: %s", metaObject()->className(), qPrintable(m_uuid),
                 qPrintable(err));
        return;
    }
    const bool changed = bytes != m_value;
    m_value = bytes;
    if (changed)
        emit valueChanged();
    valueStored();
}

void JsGattAttribute::attach(const QString& path, const QDBusConnection& conn)
{
    m_conn = conn;
    m_attached = true;
    if (m_path != path) {
        m_path = path;
        emit pathChanged();
    }
}

void JsGattAttribute::detach()
{
    m_attached = false;
}

QVariantMap JsGattAttribute::dbusProperties() const
{
    return {
        { QStringLiteral("UUID"), BluezUtil::fullUuid(m_uuid) },
        { QStringLiteral("Flags"), m_flags },
        { QStringLiteral("Value"), m_value },
    };
}

void JsGattAttribute::emitPropertiesChanged(const QVariantMap& changed)
{
    if (!m_attached)
        return;
    QDBusMessage sig = QDBusMessage::createSignal(m_path, QLatin1String(kPropertiesIface),
                                                  QStringLiteral("PropertiesChanged"));
    sig << interfaceName() << changed << QStringList();
    m_conn.send(sig);
}

bool JsGattAttribute::handleCall(const QDBusMessage& msg, const QDBusConnection& conn)
{
    const QString member = msg.member();
    const QVariantList args = msg.arguments();

    if (member == QLatin1String("ReadValue") && args.size() == 1) {
        // The handler answers with the WHOLE value; the offset is applied here
        // (long reads). `self` may be gone for a late answer.
        const QVariantMap options = optionsOf(args.at(0));
        const int offset = options.value(QStringLiteral("offset")).toInt();
        QPointer<JsGattAttribute> self(this);
        auto* request = new JsBluezRequest(msg, conn,
            [self, offset](const QVariant& value, QVariantList* out, QString* errName,
                           QString* errText) {
                QByteArray whole = self ? self->m_value : QByteArray();
                if (value.isValid() && !value.isNull()
                    && !BluezUtil::toBytes(value, BluezUtil::StringBytes::Utf8, &whole, errText)) {
                    *errName = QStringLiteral("org.bluez.Error.Failed");
                    return false;
                }
                if (offset > whole.size()) {
                    *errName = QStringLiteral("org.bluez.Error.InvalidOffset");
                    *errText = QStringLiteral("offset %1 beyond %2 bytes").arg(offset).arg(whole.size());
                    return false;
                }
                out->append(whole.mid(offset));
                return true;
            });
        request->setOptions(options);
        JsBluezRequest::dispatch(request, [this, request]() { emit readRequested(request); },
                                 [](JsBluezRequest* r) { r->resolve(); });
        return true;
    }
    if (member == QLatin1String("WriteValue") && args.size() == 2) {
        const QByteArray written = args.at(0).toByteArray();
        const QVariantMap options = optionsOf(args.at(1));
        const int offset = options.value(QStringLiteral("offset")).toInt();
        QPointer<JsGattAttribute> self(this);
        auto* request = new JsBluezRequest(msg, conn,
            [self, written, offset](const QVariant&, QVariantList*, QString* errName,
                                    QString* errText) {
                if (!self)
                    return true;
                QByteArray next = self->m_value;
                if (offset > next.size()) {
                    *errName = QStringLiteral("org.bluez.Error.InvalidOffset");
                    *errText = QStringLiteral("offset %1 beyond %2 bytes").arg(offset).arg(next.size());
                    return false;
                }
                if (offset == 0)
                    next = written;
                else
                    next = next.left(offset) + written + next.mid(offset + written.size());
                const bool changed = next != self->m_value;
                self->m_value = next;
                if (changed)
                    emit self->valueChanged();
                return true;
            });
        request->setOptions(options);
        request->setValue(written);
        JsBluezRequest::dispatch(request, [this, request]() { emit writeRequested(request); },
                                 [](JsBluezRequest* r) { r->resolve(); });
        return true;
    }
    conn.send(error(msg, "NotSupported", QStringLiteral("%1 not supported").arg(member)));
    return true;
}

// -----------------------------------------------------------------------------
// JsGattDescriptor

JsGattDescriptor::JsGattDescriptor(QObject* parent) : JsGattAttribute(parent) {}

QString JsGattDescriptor::interfaceName() const
{
    return QStringLiteral("org.bluez.GattDescriptor1");
}

QVariantMap JsGattDescriptor::dbusProperties() const
{
    QVariantMap p = JsGattAttribute::dbusProperties();
    if (m_characteristic)
        p.insert(QStringLiteral("Characteristic"),
                 QVariant::fromValue(QDBusObjectPath(m_characteristic->path())));
    return p;
}

// -----------------------------------------------------------------------------
// JsGattCharacteristic

JsGattCharacteristic::JsGattCharacteristic(QObject* parent) : JsGattAttribute(parent) {}

QQmlListProperty<JsGattDescriptor> JsGattCharacteristic::descriptors()
{
    return QQmlListProperty<JsGattDescriptor>(this, &m_descriptors);
}

void JsGattCharacteristic::addDescriptor(JsGattDescriptor* descriptor)
{
    if (!descriptor || m_descriptors.contains(descriptor))
        return;
    m_descriptors.append(descriptor);
    // A child made with `new` from JS is JavaScript-owned: without a parent
    // the GC deletes it while the tree still points at it. A QML child is
    // already parented by its document.
    if (!descriptor->parent())
        descriptor->setParent(this);
    connect(descriptor, &QObject::destroyed, this, [this, descriptor] { m_descriptors.removeAll(descriptor); });
}

QString JsGattCharacteristic::interfaceName() const
{
    return QStringLiteral("org.bluez.GattCharacteristic1");
}

QVariantMap JsGattCharacteristic::dbusProperties() const
{
    QVariantMap p = JsGattAttribute::dbusProperties();
    if (m_service)
        p.insert(QStringLiteral("Service"), QVariant::fromValue(QDBusObjectPath(m_service->path())));
    p.insert(QStringLiteral("Notifying"), m_notifying);
    return p;
}

void JsGattCharacteristic::setNotifying(bool on)
{
    if (m_notifying == on)
        return;
    m_notifying = on;
    emitPropertiesChanged({ { QStringLiteral("Notifying"), on } });
    emit notifyingChanged();
}

// BlueZ turns PropertiesChanged(Value) into an ATT notification / indication.
void JsGattCharacteristic::valueStored()
{
    if (m_notifying)
        emitPropertiesChanged({ { QStringLiteral("Value"), m_value } });
}

bool JsGattCharacteristic::notify(const QVariant& value)
{
    if (value.isValid() && !value.isNull()) {
        QByteArray bytes;
        QString err;
        if (!BluezUtil::toBytes(value, BluezUtil::StringBytes::Utf8, &bytes, &err)) {
            qWarning("GattCharacteristic %s: notify: %s", qPrintable(m_uuid), qPrintable(err));
            return false;
        }
        if (bytes != m_value) {
            m_value = bytes;
            emit valueChanged();
        }
    }
    if (!m_notifying || !m_attached)
        return false;
    emitPropertiesChanged({ { QStringLiteral("Value"), m_value } });
    return true;
}

bool JsGattCharacteristic::handleCall(const QDBusMessage& msg, const QDBusConnection& conn)
{
    const QString member = msg.member();
    if (member == QLatin1String("StartNotify") || member == QLatin1String("StopNotify")) {
        conn.send(msg.createReply());
        setNotifying(member == QLatin1String("StartNotify"));
        return true;
    }
    return JsGattAttribute::handleCall(msg, conn);
}

void JsGattCharacteristic::detachTree()
{
    if (m_notifying) {
        m_notifying = false;
        emit notifyingChanged();
    }
    detach();
    for (JsGattDescriptor* d : std::as_const(m_descriptors))
        d->detach();
}

// -----------------------------------------------------------------------------
// JsGattService

JsGattService::JsGattService(QObject* parent) : QObject(parent) {}

void JsGattService::setUuid(const QString& u)
{
    if (m_uuid == u)
        return;
    m_uuid = u;
    emit uuidChanged();
}

void JsGattService::setPrimary(bool p)
{
    if (m_primary == p)
        return;
    m_primary = p;
    emit primaryChanged();
}

void JsGattService::setPath(const QString& p)
{
    if (m_path == p)
        return;
    m_path = p;
    emit pathChanged();
}

QQmlListProperty<JsGattCharacteristic> JsGattService::characteristics()
{
    return QQmlListProperty<JsGattCharacteristic>(this, &m_characteristics);
}

void JsGattService::addCharacteristic(JsGattCharacteristic* characteristic)
{
    if (!characteristic || m_characteristics.contains(characteristic))
        return;
    m_characteristics.append(characteristic);
    // A child made with `new` from JS is JavaScript-owned: without a parent
    // the GC deletes it while the tree still points at it. A QML child is
    // already parented by its document.
    if (!characteristic->parent())
        characteristic->setParent(this);
    connect(characteristic, &QObject::destroyed, this, [this, characteristic] { m_characteristics.removeAll(characteristic); });
}

QVariantMap JsGattService::dbusProperties() const
{
    return {
        { QStringLiteral("UUID"), BluezUtil::fullUuid(m_uuid) },
        { QStringLiteral("Primary"), m_primary },
    };
}
