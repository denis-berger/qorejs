#pragma once

#include <QObject>

#include "tui/input/key.h"

// The enums of tui/input/key.h, a header without dependencies, as the globals Key and Mod: qorejs
// has them without linking Tui. They belong to no QObject, so they are repeated here.
class JsKeys : public QObject {
    Q_OBJECT

public:
    enum Key {
        Null      = tui::Null,
        Escape    = tui::Escape,
        Tab       = tui::Tab,
        Backspace = tui::Backspace,
        Enter     = tui::Enter,
        Insert    = tui::Insert,
        Delete    = tui::Delete,
        Home      = tui::Home,
        End       = tui::End,
        PageUp    = tui::PageUp,
        PageDown  = tui::PageDown,
        Up        = tui::Up,
        Down      = tui::Down,
        Left      = tui::Left,
        Right     = tui::Right,
        F1        = tui::F1,
        F2        = tui::F2,
        F3        = tui::F3,
        F4        = tui::F4,
        F5        = tui::F5,
        F6        = tui::F6,
        F7        = tui::F7,
        F8        = tui::F8,
        F9        = tui::F9,
        F10       = tui::F10,
        F11       = tui::F11,
        F12       = tui::F12,
    };
    Q_ENUM(Key)

    enum Modifier {
        NoMod = tui::NoMod,
        Shift = tui::Shift,
        Ctrl  = tui::Ctrl,
        Alt   = tui::Alt,
        Meta  = tui::Meta,
    };
    Q_ENUM(Modifier)

    explicit JsKeys(QObject* parent = nullptr) : QObject(parent) {}
};
