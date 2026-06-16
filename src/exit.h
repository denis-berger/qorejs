#pragma once

#include <QObject>

class QQmlEngine;
class EventTracker;

// Helper QObject that hosts the `exit()` global. Installed on the engine's
// global object by installExit().
class ExitHelper : public QObject {
    Q_OBJECT

public:
    explicit ExitHelper(EventTracker* tracker, QObject* parent = nullptr)
        : QObject(parent), m_tracker(tracker) {}
    Q_INVOKABLE void exit(int code = 0);

private:
    EventTracker* m_tracker;
    bool m_exitRequested = false;
};

void installExit(QQmlEngine& engine, EventTracker& tracker);
