#pragma once

#include <termios.h>

// RAII helper that puts the terminal into raw mode + alt screen with the
// cursor hidden, and restores everything on destruction. Restore also runs
// from std::atexit and from a signal handler, so abnormal exits (uncaught Qt
// fatal, SIGSEGV/ABRT/...) still leave the user's terminal usable. A signal the
// script handles itself is left to it: its exit() restores, too.
class RawMode {
public:
    explicit RawMode(bool altScreen = true);
    ~RawMode();
    RawMode(const RawMode&) = delete;
    RawMode& operator=(const RawMode&) = delete;

private:
    struct termios m_orig{};
    bool m_termiosSaved = false;
    bool m_active = false;
};

// Register whether SGR mouse tracking is currently enabled, so the shared
// restore path (RawMode destructor, std::atexit, signal handlers) emits the
// disable sequences. Without this, an abnormal exit — or our normal exit,
// which leaks the QQmlEngine and so never runs the Screen's destructor —
// leaves the terminal reporting mouse events as stray input.
void setMouseTracking(bool enabled);
