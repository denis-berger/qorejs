#pragma once

#include <QObject>

#include "tui/input/key.h"

// qorejs-local QObject mirroring the canonical tui::Key / tui::Modifier enums
// (the single source of truth in tui/input/key.h, a header-only file shared
// with the standalone Tui QML module). Exposed as the global Key.* and Mod.*
// in JS/QML modes via newQMetaObject in register-all.cpp. qorejs registers
// these itself so it needs no link dependency on the Tui module.
//
// V4 quirk #1 (narrowed): the `tui::Key`/`tui::Modifier` enums are plain
// namespace enums owned by no QObject, so there is nothing to inherit — the
// values must be pulled into a Q_ENUM on this QObject to surface via
// newQMetaObject. (Inherited Q_ENUMs DO propagate when the owner is a QObject
// base — that path doesn't apply here.)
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
