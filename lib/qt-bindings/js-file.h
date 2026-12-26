#pragma once

#include <QFile>
#include <QByteArray>
#include <QString>

#include "js-args.h"

// JS-facing wrapper for QFile. Adds Q_INVOKABLE constructors and re-exposes
// the methods that QFile/QIODevice declare as plain (non-invokable)
// public functions so they become callable from QJSEngine.
//
// Open modes come from QIODevice.* (see js-io-device.h):
//     new QFile(path).open(QIODevice.ReadOnly | QIODevice.Text)
class JsFile : public QFile {
    Q_OBJECT

public:
    Q_INVOKABLE JsFile() = default;
    Q_INVOKABLE explicit JsFile(const QString& path) : QFile(path) {}

    Q_INVOKABLE bool       open(int mode)            { return QFile::open(QIODevice::OpenMode(mode)); }
    Q_INVOKABLE void       close()                    { QFile::close(); }
    Q_INVOKABLE bool       isOpen() const             { return QFile::isOpen(); }
    Q_INVOKABLE QByteArray readAll()                  { return toScript(QFile::readAll()); }
    Q_INVOKABLE QByteArray read(qint64 max)           { return toScript(QFile::read(readSize(*this, max))); }
    Q_INVOKABLE QByteArray readLine(qint64 max = 0)   { return toScript(QFile::readLine(readSize(*this, max))); }
    Q_INVOKABLE qint64     write(const QJSValue& d) { return writeArg(*this, d); }
    Q_INVOKABLE bool       atEnd() const              { return QFile::atEnd(); }
    Q_INVOKABLE qint64     size() const               { return QFile::size(); }
    Q_INVOKABLE qint64     pos() const                { return QFile::pos(); }
    Q_INVOKABLE bool       seek(qint64 p)             { return QFile::seek(p); }
    Q_INVOKABLE bool       flush()                    { return QFile::flush(); }
    Q_INVOKABLE bool       exists() const             { return QFile::exists(); }
    Q_INVOKABLE bool       remove()                   { return QFile::remove(); }
    Q_INVOKABLE QString    fileName() const           { return QFile::fileName(); }
    Q_INVOKABLE void       setFileName(const QString& n) { QFile::setFileName(n); }
    Q_INVOKABLE QString    errorString() const        { return QFile::errorString(); }
};
