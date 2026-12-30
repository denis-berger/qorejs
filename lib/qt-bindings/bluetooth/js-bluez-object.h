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

// Base of the elements that export an object tree and register it with a BlueZ manager. `active` is
// the wish, a state machine follows BlueZ and brings the two together. A failure emits
// errorOccurred(message) and drops `active`; nothing throws, since a QML element has no engine to
// throw in. From the registration until it is Idle again it keeps the process and itself.
//
// A QML element registers when it is complete, one made in JS as soon as `active` is set. A change
// of `adapter`, `bus` or what else a registration was made with unregisters it and registers anew.
//
// bluetoothd forgets every registration when it restarts. A registered element watches org.bluez:
// it is Lost when the owner of the name goes, keeps `active` and the export, and registers again
// when the name is back. The first registration without BlueZ fails.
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

    // For the subclass. The registerCalls() go out one after the other; when one after the first
    // fails, unregisterCall() follows. unexportObjects() comes when BlueZ has let go.
    virtual QString validate() const { return QString(); }
    virtual bool exportObjects(QString* err);
    virtual void unexportObjects();
    virtual QList<QDBusMessage> registerCalls() const { return {}; }
    virtual QDBusMessage unregisterCall() const { return QDBusMessage(); }
    // What is exported at `path`, and the answer to a call to it. False if it is none of ours.
    virtual QString introspectXml(const QString& path) const { Q_UNUSED(path); return QString(); }
    virtual bool handleCall(const QDBusMessage& msg, const QDBusConnection& conn);
    virtual void stateChanged() {}      // after every transition

    void setPath(const QString& p) { m_path = p; }
    bool exportAs(QDBusConnection::VirtualObjectRegisterOption option, QString* err);
    // After a change of what a registration was made with.
    void restart();
    // Of the registration there is or is being made.
    QString adapterPath() const { return QStringLiteral("/org/bluez/") + m_usedAdapter; }
    // Every subclass calls it in its destructor, while its hooks still exist.
    void shutdown();
    State state() const { return m_state; }
    // Of the export there is, or of the next.
    QDBusConnection connection() const;
    QString usedBus() const { return m_exported ? m_exportedBus : m_bus; }
    QDBusMessage managerCall(const QString& path, const QString& iface,
                             const QString& method) const;
    void fail(const QString& message);
    // BlueZ called Release. The export goes a turn later, since this runs inside of it. While it is
    // registered this waits kReleaseGraceMs first: bluetoothd also releases on its way down.
    void bluezReleased();

private:
    class Export;

    void reconcile();
    void startRegister();
    void runRegisterCall(QList<QDBusMessage> calls, int index);
    void startUnregister();
    void setState(State s);
    void retainTracker()  { m_alive.begin(this, s_tracker); }
    void releaseTracker() { m_alive.end(this, s_tracker); }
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

    Export* m_export = nullptr;
    State m_state = Idle;
    bool m_active = false;
    bool m_complete = true;          // false between classBegin and componentComplete
    bool m_exported = false;
    bool m_restart = false;          // unregister, then register with the new values
    KeepAlive m_alive;          // until it is Idle again
    QString m_path;
    QString m_adapter = QStringLiteral("hci0");
    QString m_bus = QStringLiteral("system");
    QString m_exportedBus;
    QString m_usedAdapter = m_adapter;
    QString m_error;
};
