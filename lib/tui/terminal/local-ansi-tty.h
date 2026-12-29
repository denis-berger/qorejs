#pragma once

#include <memory>

#include "tui/terminal/ansi-tty.h"

#include <QSocketNotifier>

class RawMode;

// The controlling terminal of the process, so there is one: stdout, stdin, SIGWINCH and, with RawMode,
// termios and the restore at the end.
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

    // Before start(): the alternate screen for a Screen, not for an InlineRegion.
    void setAltScreen(bool a) override { m_altScreen = a; }

private:
    void onStdinReady();           // ::read → emit dataReceived
    void onSigwinchPipeReady();    // drain self-pipe → emit sizeChanged

    QSocketNotifier*             m_stdinNotifier    = nullptr;
    QSocketNotifier*             m_sigwinchNotifier = nullptr;
    bool                         m_started  = false;
    bool                         m_altScreen = true;
    std::unique_ptr<RawMode>     m_rawMode;

    // The signal handler may only write a byte into a pipe, which the event loop reads. Static, for the
    // handler to find it.
    static int  s_sigwinchPipe[2];
    static void sigwinchHandler(int);
};
