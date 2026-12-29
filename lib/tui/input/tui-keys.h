#pragma once

#include "key.h"

#include <QObject>
#include <QtQmlIntegration>

// `Key` in QML: the keys of input/key.h, and the modifiers for TuiMods. They have to be repeated, a
// Q_ENUM needs values of its own (V4 quirk #1).

class TuiKeys : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Key)
    QML_SINGLETON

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

    explicit TuiKeys(QObject* parent = nullptr) : QObject(parent) {}
};

// -----------------------------------------------------------------------------

// `Mod` in QML: a type has one name there, so the modifiers of TuiKeys get a second type.
class TuiMods : public TuiKeys {
    Q_OBJECT
    QML_NAMED_ELEMENT(Mod)
    QML_SINGLETON
public:
    explicit TuiMods(QObject* parent = nullptr) : TuiKeys(parent) {}
};

// -----------------------------------------------------------------------------

// `Attr` in QML, for the `attrs` of a theme: Attr.Bold | Attr.Underline. The values are those of
// tui::CellAttr (render/cell-buffer.h).
class TuiAttr : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Attr)
    QML_SINGLETON
public:
    enum Attr {
        None      = 0,
        Bold      = 1 << 0,
        Dim       = 1 << 1,
        Italic    = 1 << 2,
        Underline = 1 << 3,
        Reverse   = 1 << 4,
    };
    Q_ENUM(Attr)

    explicit TuiAttr(QObject* parent = nullptr) : QObject(parent) {}
};
