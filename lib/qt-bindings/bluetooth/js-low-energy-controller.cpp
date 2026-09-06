#include "js-low-energy-controller.h"

#include "event-tracker.h"
#include "js-low-energy-service.h"

#include <QBluetoothUuid>

thread_local EventTracker* JsLowEnergyController::s_tracker = nullptr;

// -----------------------------------------------------------------------------
// Lifetime: retained while the controller is outside UnconnectedState (the
// state edge, not the connectToDevice() call — Qt ignores a connect while
// already connecting), so an in-flight connect/disconnect and the signal
// delivery survive a script that drops its last reference.

void JsLowEnergyController::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

void JsLowEnergyController::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}

// -----------------------------------------------------------------------------

JsLowEnergyController::JsLowEnergyController(const QBluetoothDeviceInfo& remote,
                                             const QBluetoothAddress& adapter,
                                             QObject* parent)
    : QObject(parent)
    , m_ctrl(adapter.isNull()
                 ? QLowEnergyController::createCentral(remote, this)
                 : QLowEnergyController::createCentral(remote, adapter, this))
{
    connect(m_ctrl, &QLowEnergyController::connected,   this, &JsLowEnergyController::connected);
    connect(m_ctrl, &QLowEnergyController::disconnected,this, &JsLowEnergyController::disconnected);
    connect(m_ctrl, &QLowEnergyController::discoveryFinished,
            this, &JsLowEnergyController::discoveryFinished);
    connect(m_ctrl, &QLowEnergyController::serviceDiscovered, this,
            [this](const QBluetoothUuid& u) { emit serviceDiscovered(u.toString()); });
    connect(m_ctrl, &QLowEnergyController::stateChanged, this,
            [this](QLowEnergyController::ControllerState s) {
                if (s == QLowEnergyController::UnconnectedState)
                    releaseTracker();
                else
                    retainTracker();
                emit stateChanged(int(s));
            });
    connect(m_ctrl, &QLowEnergyController::errorOccurred, this,
            [this](QLowEnergyController::Error e) { emit errorOccurred(int(e)); });
}

JsLowEnergyController::~JsLowEnergyController()
{
    releaseTracker();
}

// -----------------------------------------------------------------------------

void JsLowEnergyController::connectToDevice()    { m_ctrl->connectToDevice(); }
void JsLowEnergyController::disconnectFromDevice(){ m_ctrl->disconnectFromDevice(); }
void JsLowEnergyController::discoverServices()   { m_ctrl->discoverServices(); }

QStringList JsLowEnergyController::services() const
{
    QStringList out;
    const auto svcs = m_ctrl->services();
    for (const auto& u : svcs)
        out.append(u.toString());
    return out;
}

QObject* JsLowEnergyController::createServiceObject(const QString& uuid)
{
    const auto it = m_services.constFind(uuid);
    if (it != m_services.cend())
        return it.value();

    // The raw Qt service object is parented to THIS wrapper (Qt gives the
    // caller ownership); the handle is parented to this too, one chain.
    QLowEnergyService* svc = m_ctrl->createServiceObject(QBluetoothUuid(uuid), this);
    if (!svc)
        return nullptr;   // unknown uuid or disconnected — surfaces as JS null
    auto* handle = new JsLowEnergyService(svc, this);
    m_services.insert(uuid, handle);
    return handle;
}

void JsLowEnergyController::setRemoteAddressType(int type)
{
    m_ctrl->setRemoteAddressType(
        static_cast<QLowEnergyController::RemoteAddressType>(type));
}

int     JsLowEnergyController::state() const        { return int(m_ctrl->state()); }
int     JsLowEnergyController::error() const        { return int(m_ctrl->error()); }
QString JsLowEnergyController::errorString() const  { return m_ctrl->errorString(); }
QString JsLowEnergyController::remoteAddress() const{ return m_ctrl->remoteAddress().toString(); }
QString JsLowEnergyController::remoteName() const   { return m_ctrl->remoteName(); }
int     JsLowEnergyController::mtu() const          { return m_ctrl->mtu(); }

#include "js-low-energy-controller.moc"
