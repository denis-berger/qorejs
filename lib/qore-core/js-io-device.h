#pragma once

#include <QIODevice>
#include <QObject>

// The open modes as constants in JS: QIODevice.ReadOnly and so on. Repeated here because
// QIODevice::OpenModeFlag is no Q_ENUM. Cannot be made in JS.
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
