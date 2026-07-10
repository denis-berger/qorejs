#pragma once

#include <QByteArray>

// Shared terminal enter/restore byte sequences (§5.3). Lifted out of
// raw-mode.cpp so the restore bytes have ONE source: the local controlling-TTY
// path (RawMode, incl. its async-signal-safe atexit/signal doRestore) and the
// tty-agnostic restore-seq seam (TuiTerminal::pushRestore -> setRestoreSequence)
// emit identical bytes. The local path keeps replaying these same arrays from a
// signal handler (heap QByteArrays are not async-signal-safe); non-local ttys
// (StreamTty) get them via restoreSequence() and send on stop().
namespace tui {

// Alt-screen mode: enter alt screen + hide cursor. Restore resets DECSCUSR to
// the terminal default (ESC[0 q) before showing the cursor, so a crash/exit
// mid-edit doesn't leave a bar/block cursor in the shell.
inline constexpr char kEnterAlt[]      = "\x1b[?1049h\x1b[?25l";
inline constexpr char kRestoreAlt[]    = "\x1b[0 q\x1b[?25h\x1b[?1049l";

// Inline mode: hide/show cursor only (no alt-screen switch).
inline constexpr char kEnterInline[]   = "\x1b[?25l";
inline constexpr char kRestoreInline[] = "\x1b[0 q\x1b[?25h";

// SGR extended mouse tracking disable (?1006 SGR coords, ?1002 button+drag).
inline constexpr char kDisableMouse[]  = "\x1b[?1006l\x1b[?1002l";

// The teardown bytes a tty emits on graceful stop: disable SGR mouse if it was
// tracking, then reset the cursor shape, show it, and leave the alt-screen if
// fullscreen. Built by TuiTerminal from its placement + mouse state and handed
// to the tty via TuiAnsiTty::setRestoreSequence(). Equivalent to what the local
// doRestore() emits (minus the termios restore, which is fd-local OOB).
inline QByteArray restoreSequence(bool altScreen, bool mouseTracked)
{
    QByteArray out;
    if (mouseTracked)
        out += kDisableMouse;
    out += altScreen ? kRestoreAlt : kRestoreInline;
    return out;
}

}  // namespace tui
