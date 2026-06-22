#pragma once

#include <QIODevice>
#include <QObject>

// Registered solely to expose the OpenModeFlag enum as JS-side constants
// (QIODevice.ReadOnly, .Text, etc.). Not instantiable from JS.
//
// We mirror QIODevice::OpenModeFlag values into our own Q_ENUM because
// newQMetaObject() on JS only surfaces enums declared directly on the
// registered metaobject — inherited ones don't propagate.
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
