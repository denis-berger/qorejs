#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

class QQmlEngine;
class EventTracker;
class QSocketNotifier;
class Repl;

// The REPL without a TUI: reads stdin with a QSocketNotifier, so timers and promises go on behind
// the prompt. On a terminal the kernel does the editing. A block is read on, with the prompt
// `... `, until its brackets balance. Lives as long as the engine.
class ReplSession : public QObject {
    Q_OBJECT
public:
    ReplSession(QQmlEngine& engine, QObject* parent = nullptr);

private:
    void onReadyRead();
    void ingestLine(const QString& line);
    void evaluateBuffer();
    void quit();
    void prompt();
    bool isBalanced(const QString& src) const;

    QQmlEngine&      m_engine;
    Repl*            m_repl      = nullptr;
    QSocketNotifier* m_notifier  = nullptr;
    QByteArray       m_pending;   // bytes read but not yet newline-terminated
    QString          m_buffer;    // accumulated source awaiting brace balance
    bool             m_tty        = false;
    bool             m_quit       = false;
};

// Returns -1: enter the event loop.
int runRepl(QQmlEngine& engine, EventTracker& tracker);

// The same with the Tui front-end, repl-tui.qml, for a terminal at both ends. Returns a positive
// code if that does not load.
int runReplTui(QQmlEngine& engine, EventTracker& tracker);
