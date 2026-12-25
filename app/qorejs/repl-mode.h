#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

class QQmlEngine;
class EventTracker;
class QSocketNotifier;
class Repl;

// Cooked-mode REPL front-end driven by the Qt event loop. A QSocketNotifier on
// stdin fires when input is available: on a TTY the kernel's canonical (cooked)
// line-discipline hands back whole lines and gives basic editing (backspace /
// Ctrl-W / Ctrl-U / Ctrl-D) for free, with no raw mode or termios to manage; a
// pipe just streams bytes that we reassemble into lines. Multi-line input is
// held under a `... ` prompt until braces/parens/brackets balance — a heuristic,
// since V4 exposes no incomplete-parse signal. The instance is parented to the
// engine so it lives across app.exec(), which is what lets async results
// (timers/promises/signals) interleave with the prompt and keeps exit() working.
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

// Wire the REPL onto the engine: disable the tracker's auto-quit (so the loop
// survives idle evals), construct the session, and return -1 ("enter the event
// loop"). The caller then `return app.exec();` from main.
int runRepl(QQmlEngine& engine, EventTracker& tracker);

// Rich Tui front-end for an interactive TTY: loads the embedded
// qrc:/qorejs/repl-tui.qml (InlineRegion + Input over the same shared `repl`
// core), adding line editing, history, and multi-line continuation. Returns -1
// to enter the event loop, or a positive code if the UI fails to load. Falls to
// the caller to use runRepl() instead when stdin/stdout is not a TTY.
int runReplTui(QQmlEngine& engine, EventTracker& tracker);
