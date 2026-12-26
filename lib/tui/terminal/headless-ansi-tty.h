#pragma once

#include "tui/terminal/ansi-tty.h"
#include "tui/terminal/fd-write.h"

#include <unistd.h>

// HeadlessTty — the non-interactive TuiAnsiTty endpoint for when stdout is not
// a tty (piped/file). Fixed 80x24 size, writes pass straight through to fd 1
// (so rendered text is still observable on a pipe — e.g. qoreml-smoke greps a
// label straight off stdout), but it installs NO raw mode, stdin notifier,
// SIGWINCH handler, or self-pipe, and emits no input/resize signals. Selected
// by the TuiScreenBase ctor when isatty(stdout) is false, so initTerminal()
// bails before any fd/signal work while doRender() still runs against a stable
// 80x24 grid.
//
// This retires the Slice-A invariant that forced LocalTtyAnsiTty to keep an
// uncached size() and unconditional write() for the piped path: LocalTtyAnsiTty
// is now interactive-only, and the deterministic 80x24 lives here. See
// plans/011-tui-terminal-abstraction.md, Slice A.1 + gotcha #2.
//
// Header-only: adds no signals/properties, so no Q_OBJECT / moc / .cpp.
class HeadlessTty : public TuiAnsiTty {
public:
    using TuiAnsiTty::TuiAnsiTty;

    bool write(const QByteArray& ansi) override
    {
        return tui::writeAll(STDOUT_FILENO, ansi.constData(), size_t(ansi.size()));
    }
    QSize size() const override { return QSize(80, 24); }            // fixed default
    tui::ColorTier colorTier() const override { return tui::ColorTier::Ansi16; }
    bool isInteractive() const override { return false; }            // branch trigger
    void setRawMode(bool /*on*/) override {}                          // no termios
    void setAltScreen(bool /*a*/) override {}                         // no alt-screen
    void start() override {}                                          // no-op
    void stop() override {}                                           // no-op
};
