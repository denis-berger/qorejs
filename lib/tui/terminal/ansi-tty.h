#pragma once

#include <QObject>
#include <QSize>

#include "tui/render/ansi-emitter.h"   // tui::ColorTier

// TuiAnsiTty — "the terminal endpoint on the other side". Eats ANSI out, emits
// raw keystroke bytes in, plus the small out-of-band surface (size + caps +
// raw-mode) that cannot travel in-band. Slice A of the terminal abstraction
// (plans/tui-terminal-abstraction.md): the one controlling-TTY impl is
// LocalTtyAnsiTty. Later slices add SocketAnsiTty (QTcpSocket) and
// BufferAnsiTty (headless test mock) against this same interface.
//
// Key invariant (see the plan's "critical subtlety"): write()/size() are NOT
// gated on isInteractive(). A headless render (piped stdout) still writes, and
// size() must report a fresh ioctl every call (never cached) so the default
// 80x24 holds when there is no winsize.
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
    virtual void start() = 0;                 // enter raw + install notifiers/signal
    virtual void stop()  = 0;                 // idempotent teardown

signals:
    void dataReceived(const QByteArray& bytes);   // raw keystrokes
    void sizeChanged();                            // SIGWINCH / resize
    void closed();
};
