#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>

#include "js-call.h"

class QQmlEngine;
class EventTracker;

// onSignal(name, callback), for SIGTERM, SIGINT, SIGHUP, SIGUSR1 and SIGUSR2. The OS handler writes to a
// pipe that the event loop reads. It is installed with the first callback for a signal: any other
// signal does what it does by default.
// With several engines in one process a signal goes to the engine that asked
// for it last, and back to the one before when that engine is destroyed.
class SignalHandler : public QObject {
    Q_OBJECT

public:
    SignalHandler(QQmlEngine& engine, EventTracker& tracker,
                  QObject* parent = nullptr);
    ~SignalHandler() override;

    Q_INVOKABLE void registerCallback(const QString& name, QJSValue callback);

private:
    bool ensurePipeReady();
    void onPipeActivated();

    static void signalHandler(int signo);

    QQmlEngine&   m_engine;
    EventTracker& m_tracker;
    JsCaller      m_call;
    QHash<int, QJSValue> m_callbacks;
    int m_pipefd[2] = { -1, -1 };
    class QSocketNotifier* m_notifier = nullptr;
};

void installSignalHandler(QQmlEngine& engine, EventTracker& tracker);
