#pragma once

#include <QString>
#include <Qt>

namespace tui {

// What a key event is numbered with:
//   a character      its code point ('a' is 0x61, '€' is 0x20AC)
//   Ctrl+letter      the control byte (Ctrl-C is 0x03), with Ctrl and the letter as text;
//                    Ctrl+Space is byte 0, Null with Ctrl and no text
//   everything else  Qt's number, so that both Key.Up and Qt.Key_Up are right in
//                    QML. These lie above the last code point, 0x10FFFF.
enum Key : int {
    Null     = 0,

    Escape    = Qt::Key_Escape,
    Tab       = Qt::Key_Tab,
    Backspace = Qt::Key_Backspace,
    Enter     = Qt::Key_Return,
    Insert    = Qt::Key_Insert,
    Delete    = Qt::Key_Delete,
    Home      = Qt::Key_Home,
    End       = Qt::Key_End,
    PageUp    = Qt::Key_PageUp,
    PageDown  = Qt::Key_PageDown,
    Up        = Qt::Key_Up,
    Down      = Qt::Key_Down,
    Left      = Qt::Key_Left,
    Right     = Qt::Key_Right,

    F1        = Qt::Key_F1,
    F2        = Qt::Key_F2,
    F3        = Qt::Key_F3,
    F4        = Qt::Key_F4,
    F5        = Qt::Key_F5,
    F6        = Qt::Key_F6,
    F7        = Qt::Key_F7,
    F8        = Qt::Key_F8,
    F9        = Qt::Key_F9,
    F10       = Qt::Key_F10,
    F11       = Qt::Key_F11,
    F12       = Qt::Key_F12,
};

// A character key: not a control byte, not one of the named keys.
constexpr bool isCharacter(int key) { return key >= 0x20 && key <= 0x10FFFF; }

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
