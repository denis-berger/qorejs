#pragma once

#include <QObject>
#include <QSize>

#include "tui/render/ansi-emitter.h"   // tui::ColorTier

// TuiAnsiTty — "the terminal endpoint on the other side". Eats ANSI out, emits
// raw keystroke bytes in, plus the small out-of-band surface (size + caps +
// raw-mode) that cannot travel in-band. Slice A of the terminal abstraction
// (plans/tui-terminal-abstraction.md): the controlling-TTY impl is
// LocalTtyAnsiTty (interactive), HeadlessTty covers the piped/non-tty path.
// Later slices add SocketAnsiTty (QTcpSocket) and BufferAnsiTty (scripted
// input + captured output) against this same interface.
//
// Note: write()/size() semantics are impl-specific. LocalTtyAnsiTty does a
// fresh ioctl per size() call; HeadlessTty returns a fixed 80x24 and passes
// writes to fd 1; BufferAnsiTty captures writes + scripts input/resize. The
// TuiScreenBase ctor selects the impl from isatty(stdout) (or QOREJS_TTY=buffer
// for the test double), so LocalTtyAnsiTty only ever runs interactively.
class TuiAnsiTty : public QObject {
    Q_OBJECT
public:
    explicit TuiAnsiTty(QObject* parent = nullptr) : QObject(parent) {}
    ~TuiAnsiTty() override = default;

    // Queue ANSI bytes toward the terminal. Returns false on write error.
    virtual bool write(const QByteArray& ansi) = 0;
    // Cell size of the terminal; {80,24} on ioctl failure. Fresh per call.
    virtual QSize size() const = 0;
    virtual tui::ColorTier colorTier() const = 0;
    virtual bool isInteractive() const = 0;   // isatty(stdout)
    virtual void setRawMode(bool on) = 0;     // termios
    virtual void setAltScreen(bool /*on*/) {} // alt-screen buffer vs inline (LocalTty concern)
    virtual void start() = 0;                 // enter raw + install notifiers/signal
    virtual void stop()  = 0;                 // idempotent teardown

    // Declare the teardown bytes this tty should emit on graceful stop (§5.3).
    // Built by TuiTerminal from placement + mouse state (tui::restoreSequence)
    // and pushed once placement is known, re-pushed when mouse tracking toggles.
    // LocalTty ignores it (its signal-safe doRestore replays fixed arrays); a
    // non-local tty (StreamTty) stores it and writes it in stop(). Default no-op.
    virtual void setRestoreSequence(const QByteArray& /*seq*/) {}

    // Reverse-direction surface — drive the tty instead of just talking to it.
    // Defaults are no-ops so Local/Headless are unaffected; BufferAnsiTty
    // overrides them (sendInput→dataReceived, sendResize→sizeChanged,
    // capturedOutput→accumulated writes).
    virtual void sendInput(const QByteArray& /*bytes*/) {}
    virtual void sendResize(int /*cols*/, int /*rows*/) {}
    virtual QByteArray capturedOutput() const { return {}; }

signals:
    void dataReceived(const QByteArray& bytes);   // raw keystrokes
    void sizeChanged();                            // SIGWINCH / resize
    void closed();
};
