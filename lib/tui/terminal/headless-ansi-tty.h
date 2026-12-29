#pragma once

#include "tui/terminal/ansi-tty.h"
#include "tui/terminal/fd-write.h"

#include <unistd.h>

// For a stdout that is no terminal: 80 x 24 cells, written to stdout all the same, so that a pipe shows
// the text. No keys, no raw mode, no signals: initTerminal() stops early, but frames are drawn.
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
