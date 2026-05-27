#pragma once

#include <termios.h>

// RAII helper that puts the terminal into raw mode + alt screen with the
// cursor hidden, and restores everything on destruction. Restore also runs
// from std::atexit and from a signal handler installed on first
// construction, so abnormal exits (uncaught Qt fatal, SIGSEGV/ABRT/...)
// still leave the user's terminal usable.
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
