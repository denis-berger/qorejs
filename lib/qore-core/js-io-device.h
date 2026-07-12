#pragma once

#include <QIODevice>
#include <QObject>

// Registered solely to expose the OpenModeFlag enum as JS-side constants
// (QIODevice.ReadOnly, .Text, etc.). Not instantiable from JS.
//
// We mirror QIODevice::OpenModeFlag values into our own Q_ENUM because this
// stub does NOT subclass QIODevice (it's a plain QObject), so there is no
// inheritance path for the enum — and QIODevice::OpenModeFlag isn't Q_ENUM'd
// on QIODevice anyway. A fresh Q_ENUM here is the only way to surface it.
// (Inherited Q_ENUMs DO propagate when you subclass the owner — CLAUDE.md
// quirk #1.)
class JsIoDevice : public QObject {
    Q_OBJECT

public:
    enum OpenModeFlag {
        NotOpen     = QIODevice::NotOpen,
        ReadOnly    = QIODevice::ReadOnly,
        WriteOnly   = QIODevice::WriteOnly,
        ReadWrite   = QIODevice::ReadWrite,
        Append      = QIODevice::Append,
        Truncate    = QIODevice::Truncate,
        Text        = QIODevice::Text,
        Unbuffered  = QIODevice::Unbuffered,
        NewOnly     = QIODevice::NewOnly,
        ExistingOnly= QIODevice::ExistingOnly,
    };
    Q_ENUM(OpenModeFlag)
};
