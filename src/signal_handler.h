#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>

class QQmlEngine;
class EventTracker;

// Installs the onSignal(name, callback) global. Uses a self-pipe +
// QSocketNotifier to safely bridge POSIX signals into the Qt event loop.
//
// Installs lazily: pipe and notifier are created on first onSignal() call.
// Each signal's OS handler is installed only when a callback is registered
// for that signal — unregistered signals retain their default behavior.
// Supported signals: SIGTERM, SIGINT, SIGHUP, SIGUSR1, SIGUSR2.
class SignalHandler : public QObject {
    Q_OBJECT

public:
    SignalHandler(QQmlEngine& engine, EventTracker& tracker,
                  QObject* parent = nullptr);
    ~SignalHandler() override;

    Q_INVOKABLE void registerCallback(const QString& name, QJSValue callback);

private:
    void ensurePipeReady();
    void onPipeActivated();

    static void signalHandler(int signo);

    QQmlEngine&   m_engine;
    EventTracker& m_tracker;
    QHash<int, QJSValue> m_callbacks;
    int m_pipefd[2] = { -1, -1 };
    class QSocketNotifier* m_notifier = nullptr;
    bool m_installed = false;

    static SignalHandler* s_instance;
};

void installSignalHandler(QQmlEngine& engine, EventTracker& tracker);
