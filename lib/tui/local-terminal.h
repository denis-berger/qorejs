#pragma once

#include <QByteArray>
#include <QObject>
#include <QQmlEngine>   // QML_NAMED_ELEMENT
#include <QSize>

#include <memory>

class LocalTtyAnsiTty;

// TuiLocalTerminal — a handle on the LOCAL controlling terminal for a script
// that wants raw terminal access WITHOUT running a Tui `Screen` (which owns the
// cell buffer + scene graph). Exposed to QML as `LocalTerminal` (`import Tui`)
// and to JS in any qorejs host.
//
// The keystone use case is the remote-screen client bridge: a qorejs script that
// connects a socket to a remote StreamTty host, sends the qorejs control
// handshake, renders the remote's ANSI to the local terminal verbatim, and
// forwards local keystrokes back as framed control messages. That needs termios
// raw mode + async byte-stdin + SIGWINCH + a raw stdout write — none of which
// qorejs exposes to JS directly. Rather than duplicate any of it, LocalTerminal
// COMPOSES LocalTtyAnsiTty (the single controlling-TTY impl: RawMode termios +
// alt-screen + idempotent atexit/signal restore, a stdin QSocketNotifier, and a
// SIGWINCH self-pipe) and re-skins it as input()/resized()/write()/size().
//
// Crash-safe: RawMode arms an async-signal-safe atexit/8-signal doRestore, so
// the terminal is restored even if the host is killed mid-session. Owns the
// controlling terminal — exactly one per process (don't nest inside a Screen,
// which also grabs it). Peer of the C++ LocalTtyAnsiTty, not a second instance:
// there is one controlling terminal, and only one of {Screen, LocalTerminal}
// should drive it in a given process.
class TuiLocalTerminal : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(LocalTerminal)
public:
    explicit TuiLocalTerminal(QObject* parent = nullptr);
    ~TuiLocalTerminal() override;

    // Enter raw termios (no echo/canonical/signals) + the alt-screen buffer +
    // install the stdin notifier (-> input) and SIGWINCH handler (-> resized).
    // The alt-screen enter/leave is owned HERE (crash-safe) — a remote host's
    // own ?1049h/?1049l are then redundant no-ops, but this guarantees the local
    // terminal is restored even if the remote dies without sending a restore.
    // Idempotent.
    Q_INVOKABLE void start();
    // Restore the saved termios + leave the alt-screen. Idempotent (also runs
    // from ~LocalTerminal and the RawMode atexit/signal path).
    Q_INVOKABLE void stop();

    // Current terminal size via ioctl TIOCGWINSZ ({80,24} on failure). Fresh
    // per call — use for the handshake, and resized() fires on SIGWINCH.
    Q_INVOKABLE int cols() const;
    Q_INVOKABLE int rows() const;
    Q_INVOKABLE bool isInteractive() const;   // isatty(stdout)

    // Raw write to stdout (fd 1) — renders remote ANSI verbatim, no newline.
    Q_INVOKABLE bool write(const QByteArray& bytes);

    // Build a qorejs control frame [type:u8][len:u32 BE][payload] in C++
    // (plans/011-tui-terminal-abstraction.md §4). Binary-safe — it reads
    // payload.size() directly, which JS cannot do on a QByteArray (keystroke
    // chunks may carry 0x80-ff UTF-8 / 0x1b ESC bytes whose byte length a JS
    // string's .length would miscount). type: 0x01 keys, 0x02 resize,
    // 0x03 handshake.
    Q_INVOKABLE QByteArray frame(int type, const QByteArray& payload);

signals:
    void input(const QByteArray& bytes);   // local raw keystrokes (start() on)
    void resized(int cols, int rows);      // SIGWINCH
    void closed();

private:
    std::unique_ptr<LocalTtyAnsiTty> m_tty;
};
