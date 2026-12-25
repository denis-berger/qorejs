#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QList>
#include <QObject>
#include <QQmlParserStatus>
#include <QtQmlIntegration>

#include "gc-pin.h"

class EventTracker;

// Base of the BlueZ D-Bus elements (LEAdvertisement, GattServer,
// PairingAgent): an object tree this process exports and registers with a
// BlueZ manager. `active` is the wish; a state machine (Idle / Registering /
// Registered / Unregistering) follows BlueZ and reconciles the two. Failures
// — validate(), the export, a BlueZ error — emit errorOccurred(message) and
// drop `active` back to false; nothing throws (a QML-created element's
// setter has no engine to throw on). Retains the EventTracker and is
// GC-pinned from register until back to Idle.
//
// Subclasses provide the export and the manager calls; QML-created ones
// register at componentComplete, JS-created ones as soon as `active` is set.
// `adapter`, `bus` and what a subclass passes to restart() belong to a
// registration: a change while there is one unregisters it where it is and
// registers anew.
//
// bluetoothd restarting forgets every registration. Once registered, the
// element watches org.bluez: when its owner goes, the state becomes Lost
// (`registered` false, `active` kept, the export and the tracker kept), and
// when org.bluez is owned again it registers anew. A FIRST activation without
// BlueZ still fails (errorOccurred, `active` false).
class JsBluezObject : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_ANONYMOUS

    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool registered READ isRegistered NOTIFY registeredChanged)
    Q_PROPERTY(QString path READ path CONSTANT)
    Q_PROPERTY(QString adapter READ adapter WRITE setAdapter NOTIFY adapterChanged)
    Q_PROPERTY(QString bus READ bus WRITE setBus NOTIFY busChanged)       // tests: "session"
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorOccurred)

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    explicit JsBluezObject(QObject* parent = nullptr) : QObject(parent) {}
    ~JsBluezObject() override;

    void classBegin() override { m_complete = false; }
    void componentComplete() override;

    bool active() const { return m_active; }
    void setActive(bool on);
    bool isRegistered() const { return m_state == Registered; }
    QString path() const { return m_path; }
    QString adapter() const { return m_adapter; }
    void setAdapter(const QString& a);
    QString bus() const { return m_bus; }
    void setBus(const QString& b);
    QString errorString() const { return m_error; }

signals:
    void activeChanged();
    void registeredChanged();
    void adapterChanged();
    void busChanged();
    void errorOccurred(const QString& message);
    void released();

protected:
    // Lost: was registered, bluetoothd went away; waits for it to come back.
    enum State { Idle, Registering, Registered, Unregistering, Lost };

    // Subclass hooks. The base calls registerCalls() in sequence (a failure
    // after the first sends unregisterCall() before failing), and
    // unexportObjects() once BlueZ has let go.
    virtual QString validate() const { return QString(); }
    virtual bool exportObjects(QString* err) { Q_UNUSED(err); return true; }
    virtual void unexportObjects() {}
    virtual QList<QDBusMessage> registerCalls() const { return {}; }
    virtual QDBusMessage unregisterCall() const { return QDBusMessage(); }
    virtual void stateChanged() {}      // after every transition

    void setPath(const QString& p) { m_path = p; }
    // A property a registration was made with has changed.
    void restart();
    // The adapter's object, of the registration there is or is being made.
    QString adapterPath() const { return QStringLiteral("/org/bluez/") + m_usedAdapter; }
    // Every subclass destructor calls this: unregister (fire and forget) and
    // unexport while the subclass hooks still exist.
    void shutdown();
    State state() const { return m_state; }
    // The bus the objects are (or will be) exported on.
    QDBusConnection connection() const;
    QString usedBus() const { return m_exported ? m_exportedBus : m_bus; }
    QDBusMessage managerCall(const QString& path, const QString& iface,
                             const QString& method) const;
    void fail(const QString& message);
    // BlueZ called Release: the export goes a turn later (we are inside its
    // handleMessage), `active` drops, released() fires. While registered this
    // waits kReleaseGraceMs first: bluetoothd also releases on its way down.
    void bluezReleased();

private:
    void reconcile();
    void startRegister();
    void runRegisterCall(QList<QDBusMessage> calls, int index);
    void startUnregister();
    void setState(State s);
    void retainTracker();
    void releaseTracker();
    void watchBluez();
    void bluezGone();
    void bluezBack();
    void releasedForGood();

    static thread_local EventTracker* s_tracker;

    QDBusServiceWatcher* m_watcher = nullptr;
    QString m_watchedBus;
    // Bumped when BlueZ goes: a reply from the old daemon is then stale.
    unsigned m_generation = 0;
    // >0 while re-registering after bluezBack(): failed calls retry.
    int m_recovering = 0;
    static constexpr int kRecoverTries = 20;
    static constexpr int kRecoverDelayMs = 500;
    // How long a Release waits for org.bluez to go (a restart) before it counts.
    static constexpr int kReleaseGraceMs = 1000;

    State m_state = Idle;
    bool m_active = false;
    bool m_complete = true;          // false between classBegin and componentComplete
    bool m_exported = false;
    bool m_restart = false;          // unregister, then register with the new values
    bool m_retained = false;
    GcPin m_gcPin;
    QString m_path;
    QString m_adapter = QStringLiteral("hci0");
    QString m_bus = QStringLiteral("system");
    QString m_exportedBus;
    QString m_usedAdapter = m_adapter;
    QString m_error;
};
