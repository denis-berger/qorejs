#include "js-low-energy-service.h"

#include "central-util.h"
#include "event-tracker.h"
#include "js-low-energy-characteristic.h"
#include "js-low-energy-controller.h"
#include "js-low-energy-descriptor.h"

#include <QBluetoothUuid>
#include <QQmlEngine>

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

JsLowEnergyService::JsLowEnergyService(QLowEnergyService* svc,
                                       JsLowEnergyController* owner)
    : QObject(owner)
    , m_svc(svc)
{
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
    m_svc->setParent(this);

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
                if (auto* h = handleOf(c)) {
                    h->refresh(value);
                    emit characteristicRead(h, value);
                }
            });

    connect(m_svc, &QLowEnergyService::characteristicWritten, this,
            [this](const QLowEnergyCharacteristic& c, const QByteArray& value) {
                if (auto* h = handleOf(c)) {
                    h->refresh(value);
                    emit characteristicWritten(h, value);
                }
            });

    connect(m_svc, &QLowEnergyService::characteristicChanged, this,
            [this](const QLowEnergyCharacteristic& c, const QByteArray& value) {
                if (auto* h = handleOf(c)) {
                    h->refresh(value);
                    emit characteristicChanged(h, value);
                }
            });

    connect(m_svc, &QLowEnergyService::descriptorRead, this,
            [this](const QLowEnergyDescriptor& d, const QByteArray& value) {
                if (auto* h = handleOf(d)) {
                    h->refresh(value);
                    emit descriptorRead(h, value);
                }
            });

    connect(m_svc, &QLowEnergyService::descriptorWritten, this,
            [this](const QLowEnergyDescriptor& d, const QByteArray& value) {
                if (auto* h = handleOf(d)) {
                    h->refresh(value);
                    emit descriptorWritten(h, value);
                }
            });
}

JsLowEnergyService::~JsLowEnergyService()
{
    releaseTracker();
}

// -----------------------------------------------------------------------------
// Handles: compared as Qt does, by the attribute's handle. Few enough for a list.

JsLowEnergyCharacteristic* JsLowEnergyService::handleOf(const QLowEnergyCharacteristic& c)
{
    if (!c.isValid())
        return nullptr;
    for (JsLowEnergyCharacteristic* h : std::as_const(m_chars))
        if (h->characteristic() == c)
            return h;
    m_chars.append(new JsLowEnergyCharacteristic(c, this));
    return m_chars.last();
}

JsLowEnergyDescriptor* JsLowEnergyService::handleOf(const QLowEnergyDescriptor& d)
{
    if (!d.isValid())
        return nullptr;
    for (JsLowEnergyDescriptor* h : std::as_const(m_descs))
        if (h->lowEnergyDescriptor() == d)
            return h;
    m_descs.append(new JsLowEnergyDescriptor(d, this));
    return m_descs.last();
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
        // const_cast: makes the handle on first use
        if (auto* h = const_cast<JsLowEnergyService*>(this)->handleOf(c))
            out.append(QVariant::fromValue(h));
    }
    return out;
}

QObject* JsLowEnergyService::characteristic(const QString& uuid)
{
    return handleOf(m_svc->characteristic(QBluetoothUuid(uuid)));
}

void JsLowEnergyService::readCharacteristic(JsLowEnergyCharacteristic* c)
{
    if (c)
        m_svc->readCharacteristic(c->characteristic());
}

void JsLowEnergyService::writeCharacteristic(JsLowEnergyCharacteristic* c,
                                             const QJSValue& value, int mode)
{
    const auto bytes = CentralUtil::bytesArg(this, value);
    if (c && bytes)
        m_svc->writeCharacteristic(c->characteristic(), *bytes,
                                   static_cast<QLowEnergyService::WriteMode>(mode));
}

void JsLowEnergyService::readDescriptor(JsLowEnergyDescriptor* d)
{
    if (d)
        m_svc->readDescriptor(d->lowEnergyDescriptor());
}

void JsLowEnergyService::writeDescriptor(JsLowEnergyDescriptor* d, const QJSValue& value)
{
    const auto bytes = CentralUtil::bytesArg(this, value);
    if (d && bytes)
        m_svc->writeDescriptor(d->lowEnergyDescriptor(), *bytes);
}

int JsLowEnergyService::state() const     { return int(m_svc->state()); }
int JsLowEnergyService::error() const     { return int(m_svc->error()); }
QString JsLowEnergyService::uuid() const  { return m_svc->serviceUuid().toString(); }
QString JsLowEnergyService::serviceName() const { return m_svc->serviceName(); }
