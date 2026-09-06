#include "js-bluetooth-discovery-agent.h"

#include "event-tracker.h"
#include "js-bluetooth-device.h"

thread_local EventTracker* JsBluetoothDiscoveryAgent::s_tracker = nullptr;

// -----------------------------------------------------------------------------
// Lifetime: retained while a discovery is active (start -> finished /
// canceled / errorOccurred / stop), so a scan outlives the script line that
// started it even if nothing else holds a reference.

void JsBluetoothDiscoveryAgent::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

void JsBluetoothDiscoveryAgent::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}

// -----------------------------------------------------------------------------

JsBluetoothDiscoveryAgent::JsBluetoothDiscoveryAgent(QObject* parent)
    : QBluetoothDeviceDiscoveryAgent(parent)
{
    wireSignals();
}

JsBluetoothDiscoveryAgent::JsBluetoothDiscoveryAgent(const QString& adapterAddress,
                                                     QObject* parent)
    : QBluetoothDeviceDiscoveryAgent(QBluetoothAddress(adapterAddress), parent)
{
    wireSignals();
}

void JsBluetoothDiscoveryAgent::wireSignals()
{
    connect(this, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this,
            [this](const QBluetoothDeviceInfo& info) {
                if (auto* h = handleFor(info))
                    emit deviceFound(h);
            });

    connect(this, &QBluetoothDeviceDiscoveryAgent::deviceUpdated, this,
            [this](const QBluetoothDeviceInfo& info,
                   QBluetoothDeviceInfo::Fields fields) {
                if (auto* h = handleFor(info))
                    emit deviceUpdated(h, int(fields));
            });

    connect(this, &QBluetoothDeviceDiscoveryAgent::finished, this,
            [this]() { releaseTracker(); });
    connect(this, &QBluetoothDeviceDiscoveryAgent::canceled, this,
            [this]() { releaseTracker(); });
    connect(this, &QBluetoothDeviceDiscoveryAgent::errorOccurred, this,
            [this](QBluetoothDeviceDiscoveryAgent::Error) { releaseTracker(); });
}

JsBluetoothDiscoveryAgent::~JsBluetoothDiscoveryAgent()
{
    releaseTracker();
}

// -----------------------------------------------------------------------------

JsBluetoothDevice*
JsBluetoothDiscoveryAgent::handleFor(const QBluetoothDeviceInfo& info)
{
    // Placeholder-constructed on first insert; refresh BEFORE emitting so a
    // handle holds the newest snapshot even at creation.
    const QString key = info.address().isNull()
                            ? info.deviceUuid().toString()
                            : info.address().toString();
    const auto it = m_devices.constFind(key);
    if (it != m_devices.cend()) {
        it.value()->refresh(info);
        return it.value();
    }
    auto* handle = new JsBluetoothDevice(info, this);
    m_devices.insert(key, handle);
    return handle;
}

void JsBluetoothDiscoveryAgent::start(int methods)
{
    retainTracker();
    if (methods < 0)
        QBluetoothDeviceDiscoveryAgent::start();
    else
        QBluetoothDeviceDiscoveryAgent::start(
            static_cast<QBluetoothDeviceDiscoveryAgent::DiscoveryMethods>(methods));
}

void JsBluetoothDiscoveryAgent::stop()
{
    QBluetoothDeviceDiscoveryAgent::stop();
    // canceled() will fire and release; release here too for the idle-stop
    // no-op case (guarded, so no double release).
    releaseTracker();
}

void JsBluetoothDiscoveryAgent::setLowEnergyDiscoveryTimeout(int ms)
{
    QBluetoothDeviceDiscoveryAgent::setLowEnergyDiscoveryTimeout(ms);
}

int JsBluetoothDiscoveryAgent::lowEnergyDiscoveryTimeout() const
{
    return QBluetoothDeviceDiscoveryAgent::lowEnergyDiscoveryTimeout();
}

bool    JsBluetoothDiscoveryAgent::isActive() const
{ return QBluetoothDeviceDiscoveryAgent::isActive(); }
int     JsBluetoothDiscoveryAgent::error() const
{ return int(QBluetoothDeviceDiscoveryAgent::error()); }
QString JsBluetoothDiscoveryAgent::errorString() const
{ return QBluetoothDeviceDiscoveryAgent::errorString(); }
int     JsBluetoothDiscoveryAgent::supportedDiscoveryMethods() const
{ return int(QBluetoothDeviceDiscoveryAgent::supportedDiscoveryMethods()); }

QVariantList JsBluetoothDiscoveryAgent::discoveredDevices() const
{
    QVariantList out;
    const auto devs = QBluetoothDeviceDiscoveryAgent::discoveredDevices();
    for (const auto& info : devs) {
        const QString key = info.address().isNull()
                                ? info.deviceUuid().toString()
                                : info.address().toString();
        const auto it = m_devices.constFind(key);
        if (it != m_devices.cend()) {
            it.value()->refresh(info);
            out.append(QVariant::fromValue(it.value()));
        }
    }
    return out;
}

#include "js-bluetooth-discovery-agent.moc"
