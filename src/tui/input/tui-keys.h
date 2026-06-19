#pragma once

#include <QObject>
#include <QtQmlIntegration>

// QObject wrapper that exposes tui::Key and tui::Modifier enums to QML.
// Registered as the `Tui.Key` and `Tui.Mod` singletons (see TuiMods below).
// Values are mirrored from input/key.h (V4 quirk #1: Q_ENUM values must be
// on the QObject itself, not inherited from a plain enum).

class TuiKeys : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Key)
    QML_SINGLETON

public:
    enum Key {
        Null      = 0x0000,
        Escape    = 0x1000,
        Tab       = 0x1001,
        Backspace = 0x1002,
        Enter     = 0x1003,
        Insert    = 0x1004,
        Delete    = 0x1005,
        Home      = 0x1006,
        End       = 0x1007,
        PageUp    = 0x1008,
        PageDown  = 0x1009,
        Up        = 0x100A,
        Down      = 0x100B,
        Left      = 0x100C,
        Right     = 0x100D,
        F1        = 0x1011,
        F2        = 0x1012,
        F3        = 0x1013,
        F4        = 0x1014,
        F5        = 0x1015,
        F6        = 0x1016,
        F7        = 0x1017,
        F8        = 0x1018,
        F9        = 0x1019,
        F10       = 0x101A,
        F11       = 0x101B,
        F12       = 0x101C,
    };
    Q_ENUM(Key)

    enum Modifier {
        NoMod = 0,
        Shift = 1 << 0,
        Ctrl  = 1 << 1,
        Alt   = 1 << 2,
        Meta  = 1 << 3,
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
