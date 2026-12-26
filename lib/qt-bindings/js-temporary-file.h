#pragma once

#include <QByteArray>
#include <QIODevice>
#include <QTemporaryFile>

#include "js-args.h"

// JS-facing wrapper for QTemporaryFile. Subclasses QTemporaryFile directly
// (same pattern as JsFile) and re-exposes QFile/QIODevice methods as
// Q_INVOKABLE. Uses QIODevice.ReadOnly etc. from js-io-device.h for modes.
class JsTemporaryFile : public QTemporaryFile {
    Q_OBJECT

public:
    Q_INVOKABLE JsTemporaryFile() = default;
    Q_INVOKABLE explicit JsTemporaryFile(const QString& templateName)
        : QTemporaryFile(templateName) {}

    // QTemporaryFile-specific
    Q_INVOKABLE bool    open()                           { return QTemporaryFile::open(); }
    Q_INVOKABLE bool    open(int mode)                   { return QTemporaryFile::open(QIODevice::OpenMode(mode)); }
    Q_INVOKABLE QString fileName() const                 { return QTemporaryFile::fileName(); }
    Q_INVOKABLE QString fileTemplate() const             { return QTemporaryFile::fileTemplate(); }
    Q_INVOKABLE void    setFileTemplate(const QString& n){ QTemporaryFile::setFileTemplate(n); }
    Q_INVOKABLE bool    autoRemove() const               { return QTemporaryFile::autoRemove(); }
    Q_INVOKABLE void    setAutoRemove(bool b)            { QTemporaryFile::setAutoRemove(b); }

    // Re-exposed QFile/QIODevice methods (V4 quirk #16)
    Q_INVOKABLE QByteArray readAll()                     { return toScript(QTemporaryFile::readAll()); }
    Q_INVOKABLE QByteArray read(qint64 max)              { return toScript(QTemporaryFile::read(readSize(*this, max))); }
    Q_INVOKABLE QByteArray readLine()                    { return toScript(QTemporaryFile::readLine()); }
    Q_INVOKABLE QByteArray readLine(qint64 max)          { return toScript(QTemporaryFile::readLine(readSize(*this, max))); }
    Q_INVOKABLE qint64     write(const QJSValue& d)    { return writeArg(*this, d); }
    Q_INVOKABLE void       close()                       { QTemporaryFile::close(); }
    Q_INVOKABLE bool       atEnd() const                 { return QTemporaryFile::atEnd(); }
    Q_INVOKABLE qint64     size() const                  { return QTemporaryFile::size(); }
    Q_INVOKABLE qint64     pos() const                   { return QTemporaryFile::pos(); }
    Q_INVOKABLE bool       seek(qint64 p)                { return QTemporaryFile::seek(p); }
    Q_INVOKABLE bool       flush()                       { return QTemporaryFile::flush(); }
    Q_INVOKABLE bool       isOpen() const                { return QTemporaryFile::isOpen(); }
    Q_INVOKABLE bool       exists() const                { return QTemporaryFile::exists(); }
    Q_INVOKABLE bool       remove()                      { return QTemporaryFile::remove(); }
    Q_INVOKABLE QString    errorString() const           { return QTemporaryFile::errorString(); }
};
