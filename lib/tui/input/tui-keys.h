#pragma once

#include "key.h"

#include <QObject>
#include <QtQmlIntegration>

// QObject wrapper that exposes tui::Key and tui::Modifier enums to QML.
// Registered as the `Tui.Key` and `Tui.Mod` singletons (see TuiMods below).
// The values are those of input/key.h (V4 quirk #1: Q_ENUM values must be
// on the QObject itself, not inherited from a plain enum).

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

// `Tui.Mod` singleton. A QML element carries a single name, so the modifier
// enum is surfaced through this trivial alias of TuiKeys (which already
// mirrors tui::Modifier as the Modifier Q_ENUM).
class TuiMods : public TuiKeys {
    Q_OBJECT
    QML_NAMED_ELEMENT(Mod)
    QML_SINGLETON
public:
    explicit TuiMods(QObject* parent = nullptr) : TuiKeys(parent) {}
};

// -----------------------------------------------------------------------------

// `Tui.Attr` singleton. Mirrors tui::CellAttr (render/cell-buffer.h) so a
// Theme's `attrs` fields can be written as `Tui.Attr.Bold | Tui.Attr.Underline`
// in QML.  Values must match the CellAttr bitfield exactly.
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
