#pragma once

#include <QString>

namespace tui {

// Printable ASCII characters (0x20–0x7E) use their own codepoint as the key
// value.  Special keys start at 0x1000 to avoid collisions.
enum Key : int {
    Null     = 0x0000,

    Escape   = 0x1000,
    Tab      = 0x1001,
    Backspace = 0x1002,
    Enter    = 0x1003,
    Insert   = 0x1004,
    Delete   = 0x1005,
    Home     = 0x1006,
    End      = 0x1007,
    PageUp   = 0x1008,
    PageDown = 0x1009,
    Up       = 0x100A,
    Down     = 0x100B,
    Left     = 0x100C,
    Right    = 0x100D,

    F1       = 0x1011,
    F2       = 0x1012,
    F3       = 0x1013,
    F4       = 0x1014,
    F5       = 0x1015,
    F6       = 0x1016,
    F7       = 0x1017,
    F8       = 0x1018,
    F9       = 0x1019,
    F10      = 0x101A,
    F11      = 0x101B,
    F12      = 0x101C,
};

enum Modifier : int {
    NoMod  = 0,
    Shift  = 1 << 0,
    Ctrl   = 1 << 1,
    Alt    = 1 << 2,
    Meta   = 1 << 3,
};

struct KeyEvent {
    Key     key = Null;
    int     modifiers = 0;
    QString text;

    KeyEvent() = default;
    KeyEvent(Key k, int m, QString t) : key(k), modifiers(m), text(std::move(t)) {}
    KeyEvent(Key k, Modifier m, QString t) : key(k), modifiers(m), text(std::move(t)) {}
};

enum MouseAction : int {
    MousePress      = 0,
    MouseRelease    = 1,
    MouseScrollUp   = 2,
    MouseScrollDown = 3,
    MouseMove       = 4,
};

struct MouseEvent {
    MouseAction action = MousePress;
    int button  = 0;
    int col     = 0;
    int row     = 0;
    int modifiers = 0;
};

} // namespace tui
