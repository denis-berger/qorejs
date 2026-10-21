#include "js-bluez-object.h"

#include "bluez-util.h"
#include "event-tracker.h"

#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

thread_local EventTracker* JsBluezObject::s_tracker = nullptr;

JsBluezObject::~JsBluezObject()
{
    releaseTracker();
}

// From the SUBCLASS destructor: the hooks are gone by the time ours runs.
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

void JsBluezObject::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

void JsBluezObject::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}

void JsBluezObject::componentComplete()
{
    m_complete = true;
    reconcile();
}

QDBusConnection JsBluezObject::connection() const
{
    return BluezUtil::busFor(m_exported ? m_exportedBus : m_bus);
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
}

void JsBluezObject::setBus(const QString& b)
{
    if (m_bus == b)
        return;
    m_bus = b;
    emit busChanged();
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
    else if (!m_active && m_state == Registered)
        startUnregister();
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
    QString err = validate();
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
    setState(Registering);
    runRegisterCall(registerCalls(), 0);
}

// Async on purpose: BlueZ reads the exported objects back while each call is
// pending, which a blocking call would deadlock.
void JsBluezObject::runRegisterCall(QList<QDBusMessage> calls, int index)
{
    if (index == calls.size()) {
        setState(Registered);
        reconcile();                 // deactivated meanwhile
        return;
    }
    auto* watcher = new QDBusPendingCallWatcher(connection().asyncCall(calls.at(index)), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, calls, index](QDBusPendingCallWatcher* w) {
                w->deleteLater();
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
    auto* watcher = new QDBusPendingCallWatcher(connection().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [call, finish](QDBusPendingCallWatcher* w) {
                w->deleteLater();
                const QDBusPendingReply<> reply = *w;
                finish(reply.isError() ? QStringLiteral("%1: %2: %3").arg(
                                             call.member(), reply.error().name(),
                                             reply.error().message())
                                       : QString());
            });
}

void JsBluezObject::bluezReleased()
{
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
