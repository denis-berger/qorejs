#pragma once

#include <termios.h>

// Raw mode and alternate screen, without a cursor, until it is destroyed. The terminal is also
// restored at exit and by a signal handler, so that a crash leaves it usable. A signal the script
// handles itself is left to it: its exit() restores, too.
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

// Whether the terminal reports the mouse: then the restore has to end that, or the shell gets the
// reports as input. The engine may be leaked at exit, so ~Screen cannot be relied on.
void setMouseTracking(bool enabled);
