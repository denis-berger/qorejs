#pragma once

#include <memory>

#include "tui/terminal/ansi-tty.h"

#include <QSocketNotifier>

class RawMode;

// LocalTtyAnsiTty — the single controlling-TTY implementation of TuiAnsiTty.
// Naturally a singleton: one controlling terminal per process. ALL the
// process-global fd/signal mess that used to live in TuiScreenBase now lives
// here (plans/011-tui-terminal-abstraction.md Slice A):
//
//   Step 1: output/caps indirection — write/size/isInteractive/colorTier.
//   Step 2: stdin read → dataReceived.
//   Step 3: SIGWINCH self-pipe + handler → sizeChanged.
//   Step 4 (this file): RawMode (termios + alt-screen + atexit/signal restore).
class LocalTtyAnsiTty : public TuiAnsiTty {
    Q_OBJECT
public:
    explicit LocalTtyAnsiTty(QObject* parent = nullptr);
    ~LocalTtyAnsiTty() override;

    bool write(const QByteArray& ansi) override;
    QSize size() const override;
    tui::ColorTier colorTier() const override;
    bool isInteractive() const override;
    void setRawMode(bool /*on*/) override {}   // RawMode owns termios via start/stop
    void start() override;                      // idempotent: RawMode + stdin + SIGWINCH
    void stop() override;                       // idempotent teardown
    bool selfRestoresOnExit() const override { return true; }  // RawMode atexit/signal path
    bool ownsControllingTerminal() const override { return true; }  // THE one controlling TTY (§6)

    // altScreen selects the alt-screen buffer vs inline; the screen sets it
    // from its subclass (TuiScreen=true, InlineRegion=false) before start()
    // so RawMode enters the right mode. No-op on the base/HeadlessTty.
    void setAltScreen(bool a) override { m_altScreen = a; }

private:
    void onStdinReady();           // ::read → emit dataReceived
    void onSigwinchPipeReady();    // drain self-pipe → emit sizeChanged

    QSocketNotifier*             m_stdinNotifier    = nullptr;
    QSocketNotifier*             m_sigwinchNotifier = nullptr;
    bool                         m_started  = false;
    bool                         m_altScreen = true;
    std::unique_ptr<RawMode>     m_rawMode;

    // SIGWINCH arrives in async-signal context, so the handler writes a byte to
    // a self-pipe that the event loop drains (classic self-pipe trick). The
    // pipe + handler are class-static so the signal handler can reach them
    // without chasing a destroyed instance.
    static int  s_sigwinchPipe[2];
    static void sigwinchHandler(int);
};
