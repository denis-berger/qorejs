#include "js-low-energy-service.h"

#include "event-tracker.h"
#include "js-low-energy-characteristic.h"
#include "js-low-energy-controller.h"
#include "js-low-energy-descriptor.h"

#include <QBluetoothUuid>

thread_local EventTracker* JsLowEnergyService::s_tracker = nullptr;

// -----------------------------------------------------------------------------
// Lifetime: retained while a discoverDetails() is in flight so the loop (and
// the pending reply) survives; released on the terminal state change.

void JsLowEnergyService::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

void JsLowEnergyService::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}

// -----------------------------------------------------------------------------
// Live lookups: re-fetch value types from the service object so a handle is
// never refreshed from a stale copy (value-type members snapshot).

static QLowEnergyDescriptor liveDescriptor(QLowEnergyService* svc,
                                           const QBluetoothUuid& uuid)
{
    const auto chars = svc->characteristics();
    for (const auto& c : chars) {
        const QLowEnergyDescriptor d = c.descriptor(uuid);
        if (d.isValid())
            return d;
    }
    return QLowEnergyDescriptor();
}

// -----------------------------------------------------------------------------

JsLowEnergyService::JsLowEnergyService(QLowEnergyService* svc,
                                       JsLowEnergyController* owner)
    : QObject(owner)
    , m_svc(svc)
{
    connect(m_svc, &QLowEnergyService::stateChanged, this,
            [this](QLowEnergyService::ServiceState s) {
                if (s != QLowEnergyService::RemoteServiceDiscovering)
                    releaseTracker();
                emit stateChanged(int(s));
            });

    connect(m_svc, &QLowEnergyService::errorOccurred, this,
            [this](QLowEnergyService::ServiceError e) {
                releaseTracker();
                emit errorOccurred(int(e));
            });

    connect(m_svc, &QLowEnergyService::characteristicRead, this,
            [this](const QLowEnergyCharacteristic& c, const QByteArray& value) {
                if (auto* h = charHandle(c.uuid())) {
                    h->refresh(m_svc->characteristic(c.uuid()), value);
                    emit characteristicRead(h, value);
                }
            });

    connect(m_svc, &QLowEnergyService::characteristicWritten, this,
            [this](const QLowEnergyCharacteristic& c, const QByteArray& value) {
                if (auto* h = charHandle(c.uuid())) {
                    h->refresh(m_svc->characteristic(c.uuid()), value);
                    emit characteristicWritten(h, value);
                }
            });

    connect(m_svc, &QLowEnergyService::characteristicChanged, this,
            [this](const QLowEnergyCharacteristic& c, const QByteArray& value) {
                if (auto* h = charHandle(c.uuid())) {
                    h->refresh(m_svc->characteristic(c.uuid()), value);
                    emit characteristicChanged(h, value);
                }
            });

    connect(m_svc, &QLowEnergyService::descriptorRead, this,
            [this](const QLowEnergyDescriptor& d, const QByteArray& value) {
                if (auto* h = descHandle(d.uuid())) {
                    h->refresh(liveDescriptor(m_svc, d.uuid()), value);
                    emit descriptorRead(h, value);
                }
            });

    connect(m_svc, &QLowEnergyService::descriptorWritten, this,
            [this](const QLowEnergyDescriptor& d, const QByteArray& value) {
                if (auto* h = descHandle(d.uuid())) {
                    h->refresh(liveDescriptor(m_svc, d.uuid()), value);
                    emit descriptorWritten(h, value);
                }
            });
}

JsLowEnergyService::~JsLowEnergyService()
{
    releaseTracker();
}

// -----------------------------------------------------------------------------
// Handle caches — keyed by uuid, parented to this (CppOwnership; JS must not
// destroy() them), identity stable across signals and lookups.

JsLowEnergyCharacteristic*
JsLowEnergyService::charHandle(const QBluetoothUuid& uuid)
{
    const auto it = m_chars.constFind(uuid);
    if (it != m_chars.cend())
        return it.value();
    const QLowEnergyCharacteristic c = m_svc->characteristic(uuid);
    if (!c.isValid())
        return nullptr;
    auto* h = new JsLowEnergyCharacteristic(c, this, this);
    m_chars.insert(uuid, h);
    return h;
}

JsLowEnergyDescriptor*
JsLowEnergyService::descHandle(const QBluetoothUuid& uuid)
{
    const auto it = m_descs.constFind(uuid);
    if (it != m_descs.cend())
        return it.value();
    // Search every characteristic for the descriptor.
    const auto chars = m_svc->characteristics();
    for (const auto& c : chars) {
        const QLowEnergyDescriptor d = c.descriptor(uuid);
        if (d.isValid()) {
            auto* h = new JsLowEnergyDescriptor(d, this);
            m_descs.insert(uuid, h);
            return h;
        }
    }
    return nullptr;
}

// -----------------------------------------------------------------------------

// Qt 6.8 BlueZ D-Bus: SkipValueDiscovery queues no reads of its own, then
// flags the LAST job of the controller-wide GATT queue as its end. Called
// from a characteristicRead/Written handler, that queue still holds the
// finished job (popped after the emit), so the flag lands on it and the
// service never reaches RemoteServiceDiscovered. Defer to the loop, past
// the pop. (A read/write issued just before still races — documented.)
void JsLowEnergyService::discoverDetails(int mode)
{
    retainTracker();
    const auto m = static_cast<QLowEnergyService::DiscoveryMode>(mode);
    if (m == QLowEnergyService::SkipValueDiscovery) {
        QMetaObject::invokeMethod(this, [this, m] { m_svc->discoverDetails(m); },
                                  Qt::QueuedConnection);
        return;
    }
    m_svc->discoverDetails(m);
}

QVariantList JsLowEnergyService::characteristics() const
{
    QVariantList out;
    const auto chars = m_svc->characteristics();
    for (const auto& c : chars) {
        // go through the cache (const_cast: charHandle is a lazy cache fill)
        if (auto* h = const_cast<JsLowEnergyService*>(this)->charHandle(c.uuid()))
            out.append(QVariant::fromValue(h));
    }
    return out;
}

QObject* JsLowEnergyService::characteristic(const QString& uuid)
{
    return charHandle(QBluetoothUuid(uuid));
}

void JsLowEnergyService::readCharacteristic(JsLowEnergyCharacteristic* c)
{
    if (!c)
        return;
    m_svc->readCharacteristic(m_svc->characteristic(QBluetoothUuid(c->uuid())));
}

void JsLowEnergyService::writeCharacteristic(JsLowEnergyCharacteristic* c,
                                             const QByteArray& value, int mode)
{
    if (!c)
        return;
    m_svc->writeCharacteristic(m_svc->characteristic(QBluetoothUuid(c->uuid())),
                               value,
                               static_cast<QLowEnergyService::WriteMode>(mode));
}

void JsLowEnergyService::readDescriptor(JsLowEnergyDescriptor* d)
{
    if (!d)
        return;
    const QLowEnergyDescriptor live = liveDescriptor(m_svc, QBluetoothUuid(d->uuid()));
    if (live.isValid())
        m_svc->readDescriptor(live);
}

void JsLowEnergyService::writeDescriptor(JsLowEnergyDescriptor* d,
                                         const QByteArray& value)
{
    if (!d)
        return;
    const QLowEnergyDescriptor live = liveDescriptor(m_svc, QBluetoothUuid(d->uuid()));
    if (live.isValid())
        m_svc->writeDescriptor(live, value);
}

int JsLowEnergyService::state() const     { return int(m_svc->state()); }
int JsLowEnergyService::error() const     { return int(m_svc->error()); }
QString JsLowEnergyService::uuid() const  { return m_svc->serviceUuid().toString(); }
QString JsLowEnergyService::serviceName() const { return m_svc->serviceName(); }

#include "js-low-energy-service.moc"
