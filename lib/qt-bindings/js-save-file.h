#pragma once

#include <QByteArray>
#include <QIODevice>
#include <QSaveFile>
#include <QString>

#include "js-args.h"

// JS-facing wrapper for QSaveFile. Subclasses QSaveFile directly and
// re-exposes write methods plus the commit/cancelWriting atomics as
// Q_INVOKABLE. Uses QIODevice.WriteOnly from js-io-device.h for open mode.
class JsSaveFile : public QSaveFile {
    Q_OBJECT

public:
    Q_INVOKABLE JsSaveFile() = default;
    Q_INVOKABLE explicit JsSaveFile(const QString& name) : QSaveFile(name) {}

    Q_INVOKABLE bool    open(int mode)              { return QSaveFile::open(QIODevice::OpenMode(mode)); }
    Q_INVOKABLE qint64  write(const QJSValue& d)  { return writeArg(*this, d); }
    Q_INVOKABLE bool    commit()                    { return QSaveFile::commit(); }
    Q_INVOKABLE void    cancelWriting()             { QSaveFile::cancelWriting(); }
    Q_INVOKABLE QString fileName() const            { return QSaveFile::fileName(); }
    Q_INVOKABLE qint64  pos() const                 { return QSaveFile::pos(); }
    Q_INVOKABLE qint64  size() const                { return QSaveFile::size(); }
    Q_INVOKABLE bool    isOpen() const              { return QSaveFile::isOpen(); }
    Q_INVOKABLE QString errorString() const         { return QSaveFile::errorString(); }
    Q_INVOKABLE void    setDirectWriteFallback(bool b) { QSaveFile::setDirectWriteFallback(b); }
    Q_INVOKABLE bool    directWriteFallback() const { return QSaveFile::directWriteFallback(); }
};
