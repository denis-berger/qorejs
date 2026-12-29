#pragma once

#include <QByteArray>

// What enters and what restores a terminal, for RawMode and for restoreSequence(). Fixed arrays,
// since a signal handler cannot use a QByteArray.
namespace tui {

// The restore also resets the shape of the cursor (ESC[0 q), or the shell would have the one of the
// text field.
inline constexpr char kEnterAlt[]      = "\x1b[?1049h\x1b[?25l";
inline constexpr char kRestoreAlt[]    = "\x1b[0 q\x1b[?25h\x1b[?1049l";

// The same without the alternate screen.
inline constexpr char kEnterInline[]   = "\x1b[?25l";
inline constexpr char kRestoreInline[] = "\x1b[0 q\x1b[?25h";

// The two modes syncMouseTracking() switches on: 1006 SGR coordinates, 1002 buttons and dragging.
inline constexpr char kDisableMouse[]  = "\x1b[?1006l\x1b[?1002l";

// For a terminal that is not the local one (TuiAnsiTty::setRestoreSequence()): the same as
// doRestore() sends.
inline QByteArray restoreSequence(bool altScreen, bool mouseTracked)
{
    QByteArray out;
    if (mouseTracked)
        out += kDisableMouse;
    out += altScreen ? kRestoreAlt : kRestoreInline;
    return out;
}

}  // namespace tui
