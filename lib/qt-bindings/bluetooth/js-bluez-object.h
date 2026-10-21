#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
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
    enum State { Idle, Registering, Registered, Unregistering };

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
    // Every subclass destructor calls this: unregister (fire and forget) and
    // unexport while the subclass hooks still exist.
    void shutdown();
    State state() const { return m_state; }
    // The bus the objects are (or will be) exported on.
    QDBusConnection connection() const;
    QDBusMessage managerCall(const QString& path, const QString& iface,
                             const QString& method) const;
    void fail(const QString& message);
    // BlueZ called Release: the export goes a turn later (we are inside its
    // handleMessage), `active` drops, released() fires.
    void bluezReleased();

private:
    void reconcile();
    void startRegister();
    void runRegisterCall(QList<QDBusMessage> calls, int index);
    void startUnregister();
    void setState(State s);
    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;

    State m_state = Idle;
    bool m_active = false;
    bool m_complete = true;          // false between classBegin and componentComplete
    bool m_exported = false;
    bool m_retained = false;
    GcPin m_gcPin;
    QString m_path;
    QString m_adapter = QStringLiteral("hci0");
    QString m_bus = QStringLiteral("system");
    QString m_exportedBus;
    QString m_error;
};
