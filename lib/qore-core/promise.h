#pragma once

#include <QObject>

class QQmlEngine;
class EventTracker;

// Bridges retain/release to JS so the signalToPromise() shim can keep the
// event loop alive while a promise is pending.
class TrackerBridge : public QObject {
    Q_OBJECT

public:
    TrackerBridge(EventTracker& t, QObject* parent = nullptr)
        : QObject(parent), m_t(t) {}
    ~TrackerBridge() override;   // releases for promises that never settled
    Q_INVOKABLE void retain();
    Q_INVOKABLE void release();

private:
    EventTracker& m_t;
    int           m_held = 0;
};

// Installs signalToPromise(obj, signalName) as a JS global. Implementation
// is a tiny shim that uses Qt's built-in signal `.connect()` / `.disconnect()`
// machinery exposed by QQmlEngine on QObject signals.
void installPromise(QQmlEngine& engine, EventTracker& tracker);
