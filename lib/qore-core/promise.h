#pragma once

#include <QObject>

class QQmlEngine;
class EventTracker;

// retain() and release() for signalToPromise(), in JS.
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

// Installs the global signalToPromise(obj, signalName).
void installPromise(QQmlEngine& engine, EventTracker& tracker);
