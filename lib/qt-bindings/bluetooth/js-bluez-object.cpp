#include "js-bluez-object.h"

#include "bluez-util.h"

#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVirtualObject>
#include <QTimer>

thread_local EventTracker* JsBluezObject::s_tracker = nullptr;

// The exported object. It passes the calls on, all but Introspect, which Qt does not answer for a
// virtual object.
class JsBluezObject::Export : public QDBusVirtualObject {
public:
    explicit Export(JsBluezObject* owner) : QDBusVirtualObject(owner), m_owner(owner) {}

    QString introspect(const QString& path) const override { return m_owner->introspectXml(path); }

    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& conn) override
    {
        if (msg.type() != QDBusMessage::MethodCallMessage)
            return false;
        const QString iface = msg.interface();
        if (msg.member() != QLatin1String("Introspect")
            || !(iface.isEmpty() || iface == QLatin1String("org.freedesktop.DBus.Introspectable")))
            return m_owner->handleCall(msg, conn);
        BluezUtil::answer(conn, msg, { QStringLiteral("<node>\n") + introspect(msg.path())
                                       + QStringLiteral("\n</node>\n") });
        return true;
    }

private:
    JsBluezObject* m_owner;
};

JsBluezObject::~JsBluezObject()
{
    releaseTracker();
}

void JsBluezObject::shutdown()
{
    if (m_state == Registering || m_state == Registered) {
        // Fire and forget; BlueZ also drops everything when our bus name goes.
        const QDBusMessage call = unregisterCall();
        if (call.type() == QDBusMessage::MethodCallMessage)
            connection().send(call);
    }
    if (m_exported) {
        unexportObjects();
        m_exported = false;
    }
    m_state = Idle;
}

bool JsBluezObject::exportAs(QDBusConnection::VirtualObjectRegisterOption option, QString* err)
{
    if (!m_export)
        m_export = new Export(this);
    if (connection().registerVirtualObject(m_path, m_export, option))
        return true;
    *err = QStringLiteral("cannot export %1 on the %2 bus").arg(m_path, m_bus);
    return false;
}

bool JsBluezObject::exportObjects(QString* err)
{
    return exportAs(QDBusConnection::SingleNode, err);
}

void JsBluezObject::unexportObjects()
{
    connection().unregisterObject(m_path);
}

bool JsBluezObject::handleCall(const QDBusMessage&, const QDBusConnection&)
{
    return false;
}

void JsBluezObject::componentComplete()
{
    m_complete = true;
    reconcile();
}

QDBusConnection JsBluezObject::connection() const
{
    return BluezUtil::busFor(usedBus());
}

QDBusMessage JsBluezObject::managerCall(const QString& path, const QString& iface,
                                        const QString& method) const
{
    return QDBusMessage::createMethodCall(QStringLiteral("org.bluez"), path, iface, method);
}

void JsBluezObject::setActive(bool on)
{
    if (m_active == on)
        return;
    m_active = on;
    emit activeChanged();
    reconcile();
}

void JsBluezObject::setAdapter(const QString& a)
{
    if (m_adapter == a)
        return;
    m_adapter = a;
    emit adapterChanged();
    restart();
}

void JsBluezObject::setBus(const QString& b)
{
    if (m_bus == b)
        return;
    m_bus = b;
    emit busChanged();
    restart();
}

void JsBluezObject::restart()
{
    if (m_state == Idle)
        return;
    m_restart = true;
    reconcile();
}

void JsBluezObject::setState(State s)
{
    const bool wasRegistered = m_state == Registered;
    m_state = s;
    if (s == Idle)
        releaseTracker();
    else
        retainTracker();
    stateChanged();
    if (wasRegistered != (s == Registered))
        emit registeredChanged();
}

void JsBluezObject::reconcile()
{
    if (!m_complete)
        return;
    if (m_active && m_state == Idle)
        startRegister();
    else if ((!m_active || m_restart) && m_state == Registered)
        startUnregister();
    else if (m_state == Lost && (!m_active || m_exportedBus != m_bus)) {
        // Nothing to unregister: the daemon that held it is gone.
        ++m_generation;
        unexportObjects();
        m_exported = false;
        m_recovering = 0;
        setState(Idle);
        reconcile();                 // still wanted, on another bus
    }
}

void JsBluezObject::fail(const QString& message)
{
    m_error = message;
    emit errorOccurred(message);
    if (m_active) {
        m_active = false;
        emit activeChanged();
    }
    reconcile();
}

void JsBluezObject::startRegister()
{
    m_restart = false;
    m_usedAdapter = m_adapter;
    QString err = validate();
    if (m_bus != QLatin1String("system") && m_bus != QLatin1String("session"))
        err = QStringLiteral("bus must be \"system\" or \"session\", got \"%1\"").arg(m_bus);
    if (err.isEmpty() && m_exported && m_exportedBus != m_bus) {
        unexportObjects();           // bus changed since the last run
        m_exported = false;
    }
    if (err.isEmpty() && !m_exported) {
        m_exportedBus = m_bus;
        m_exported = true;           // connection() now follows m_exportedBus
        QDBusConnection conn = connection();
        if (!conn.isConnected()) {
            err = QStringLiteral("no %1 bus: %2").arg(m_bus, conn.lastError().message());
            m_exported = false;
        } else if (!exportObjects(&err)) {
            m_exported = false;
        }
    }
    if (!err.isEmpty()) {
        fail(err);
        return;
    }
    m_error.clear();
    watchBluez();
    setState(Registering);
    runRegisterCall(registerCalls(), 0);
}

// Not blocking: BlueZ reads the exported objects while each call is pending.
void JsBluezObject::runRegisterCall(QList<QDBusMessage> calls, int index)
{
    if (index == calls.size()) {
        m_recovering = 0;
        setState(Registered);
        reconcile();                 // deactivated or changed meanwhile
        return;
    }
    const unsigned gen = m_generation;
    auto* watcher = new QDBusPendingCallWatcher(connection().asyncCall(calls.at(index)), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, calls, index, gen](QDBusPendingCallWatcher* w) {
                w->deleteLater();
                if (gen != m_generation)
                    return;          // that daemon is gone; bluezGone() took over
                const QDBusPendingReply<> reply = *w;
                if (!reply.isError()) {
                    runRegisterCall(calls, index + 1);
                    return;
                }
                if (index > 0) {
                    const QDBusMessage undo = unregisterCall();
                    if (undo.type() == QDBusMessage::MethodCallMessage)
                        connection().send(undo);    // reply ignored
                }
                // The adapters of a bluetoothd that has just started appear after its name does:
                // try again for a while.
                if (m_recovering > 0 && m_recovering < kRecoverTries && m_active) {
                    m_recovering++;
                    setState(Lost);
                    QTimer::singleShot(kRecoverDelayMs, this, [this, gen]() {
                        if (gen != m_generation || m_state != Lost || !m_active)
                            return;
                        setState(Idle);
                        reconcile();
                    });
                    return;
                }
                m_recovering = 0;
                setState(Idle);
                fail(QStringLiteral("%1: %2: %3").arg(calls.at(index).member(),
                                                      reply.error().name(),
                                                      reply.error().message()));
            });
}

void JsBluezObject::startUnregister()
{
    setState(Unregistering);
    auto finish = [this](const QString& err) {
        unexportObjects();
        m_exported = false;
        setState(Idle);
        if (!err.isEmpty()) {
            m_error = err;
            emit errorOccurred(err);
        }
        reconcile();                 // re-activated meanwhile
    };
    const QDBusMessage call = unregisterCall();
    if (call.type() != QDBusMessage::MethodCallMessage) {
        finish(QString());
        return;
    }
    const unsigned gen = m_generation;
    auto* watcher = new QDBusPendingCallWatcher(connection().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, call, finish, gen](QDBusPendingCallWatcher* w) {
                w->deleteLater();
                if (gen != m_generation)
                    return;          // bluezGone() finished it already
                const QDBusPendingReply<> reply = *w;
                finish(reply.isError() ? QStringLiteral("%1: %2: %3").arg(
                                             call.member(), reply.error().name(),
                                             reply.error().message())
                                       : QString());
            });
}

void JsBluezObject::bluezReleased()
{
    // A bluetoothd that ends calls Release too, just before its name goes. So this is Lost for a
    // moment: when the name goes (bluezGone() counts the generation up) it was a restart, else BlueZ
    // really let go.
    if ((m_state == Registered || m_state == Registering) && m_watcher) {
        ++m_generation;
        const unsigned gen = m_generation;
        setState(Lost);
        QTimer::singleShot(kReleaseGraceMs, this, [this, gen]() {
            if (gen == m_generation && m_state == Lost)
                releasedForGood();
        });
        return;
    }
    releasedForGood();
}

void JsBluezObject::releasedForGood()
{
    ++m_generation;                  // an unregister call may still be open
    QMetaObject::invokeMethod(this, [this]() {
        if (m_state == Idle && m_exported) {   // not re-activated meanwhile
            unexportObjects();
            m_exported = false;
        }
    }, Qt::QueuedConnection);
    setState(Idle);
    if (m_active) {
        m_active = false;
        emit activeChanged();
    }
    emit released();
}

void JsBluezObject::watchBluez()
{
    if (m_watcher && m_watchedBus == m_exportedBus)
        return;
    delete m_watcher;
    m_watchedBus = m_exportedBus;
    m_watcher = new QDBusServiceWatcher(QStringLiteral("org.bluez"), connection(),
                                        QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString&, const QString& oldOwner, const QString& newOwner) {
                if (!oldOwner.isEmpty())
                    bluezGone();
                if (!newOwner.isEmpty())
                    bluezBack();
            });
}

void JsBluezObject::bluezGone()
{
    switch (m_state) {
    case Registering:
    case Registered:
        ++m_generation;
        m_recovering = 0;
        setState(Lost);              // `active` and the export stay
        reconcile();                 // deactivated meanwhile: drop it now
        break;
    case Unregistering:
        ++m_generation;
        unexportObjects();
        m_exported = false;
        setState(Idle);
        reconcile();
        break;
    case Lost:
        ++m_generation;              // cancels a pending Release grace
        break;
    case Idle:
        break;
    }
}

void JsBluezObject::bluezBack()
{
    if (m_state != Lost || !m_active)
        return;
    m_recovering = 1;
    setState(Idle);
    reconcile();                     // registers on the new daemon
}
