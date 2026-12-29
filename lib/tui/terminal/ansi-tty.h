#pragma once

#include <QObject>
#include <QSize>

#include "tui/render/ansi-emitter.h"   // tui::ColorTier

// The terminal at the other end: ANSI goes out, the bytes of keys come in, and beside them what
// does not travel in that stream (size, colors, raw mode). Which one there is:
// docs/internals/05-tui-internals.md.
class TuiAnsiTty : public QObject {
    Q_OBJECT
public:
    explicit TuiAnsiTty(QObject* parent = nullptr) : QObject(parent) {}
    ~TuiAnsiTty() override = default;

    // False when it cannot be written.
    virtual bool write(const QByteArray& ansi) = 0;
    // In cells. Asked for each time, 80 x 24 if it cannot be found out.
    virtual QSize size() const = 0;
    virtual tui::ColorTier colorTier() const = 0;
    virtual bool isInteractive() const = 0;   // isatty(stdout)
    virtual void setRawMode(bool on) = 0;     // termios
    virtual void setAltScreen(bool /*on*/) {} // alt-screen buffer vs inline (LocalTty concern)
    virtual void start() = 0;                 // enter raw + install notifiers/signal
    virtual void stop()  = 0;                 // idempotent teardown

    // What restores the terminal, for one that has to send it itself in stop() (a StreamTty). Told
    // again when placement or mouse change. A local one has fixed bytes for its signal handler.
    virtual void setRestoreSequence(const QByteArray& /*seq*/) {}

    // Whether it restores the terminal by itself when the process ends, at a signal too. For one
    // that does not the screen calls stop() at aboutToQuit.
    virtual bool selfRestoresOnExit() const { return false; }

    // Whether it is THE controlling terminal (fds 0 and 1, SIGWINCH, termios). There is one per
    // process, so one Screen can have it, and that one may take the messages of the process.
    virtual bool ownsControllingTerminal() const { return false; }

    // Whether size and colors are known. A peer at a socket tells them some time after start(), and no
    // frame is drawn before that. The first one comes with sizeChanged().
    virtual bool ready() const { return true; }

    // For tests: what BufferAnsiTty does. No others do.
    virtual void sendInput(const QByteArray& /*bytes*/) {}
    virtual void sendResize(int /*cols*/, int /*rows*/) {}
    virtual QByteArray capturedOutput() const { return {}; }

signals:
    void dataReceived(const QByteArray& bytes);   // raw keystrokes
    void sizeChanged();                            // SIGWINCH / resize
    void colorTierChanged();                       // §7.1: caps changed after construction
    void restarted();                              // the peer is empty again: a browser page
                                                   // that was reloaded. All modes are reset
    void closed();
};
