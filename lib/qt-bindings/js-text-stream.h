#pragma once

#include <QIODevice>
#include <QJSValue>
#include <QObject>
#include <QStringConverter>
#include <QTextStream>

// JS-facing wrapper for QTextStream. QTextStream is not a QIODevice — it
// operates on one, and holds a bare pointer to it. The device is not the stream's: a
// script goes on using it, and may put several streams on it. So the stream holds the
// script's value of it, which keeps the garbage collector off, and lets go of a device
// that is destroyed.
class JsTextStream : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE explicit JsTextStream(const QJSValue& device);

    Q_INVOKABLE QString  readLine()            { return m_ts.readLine(); }
    Q_INVOKABLE QString  readLine(qint64 max)  { return m_ts.readLine(max); }
    Q_INVOKABLE QString  readAll()             { return m_ts.readAll(); }
    Q_INVOKABLE void     write(const QString& text) { m_ts << text; }
    Q_INVOKABLE bool     atEnd() const         { return m_ts.atEnd(); }
    Q_INVOKABLE void     flush()               { m_ts.flush(); }
    Q_INVOKABLE bool     seek(qint64 pos)      { return m_ts.seek(pos); }
    Q_INVOKABLE qint64   pos() const           { return m_ts.pos(); }
    Q_INVOKABLE int      status() const        { return int(m_ts.status()); }
    Q_INVOKABLE void     setStatus(int s)      { m_ts.setStatus(QTextStream::Status(s)); }
    Q_INVOKABLE void     resetStatus()         { m_ts.resetStatus(); }
    Q_INVOKABLE void     setEncoding(int enc);
    Q_INVOKABLE int      encoding() const      { return int(m_ts.encoding()); }
    Q_INVOKABLE bool     isValid() const       { return m_ts.device() != nullptr; }

    enum Status {
        Ok             = QTextStream::Ok,
        ReadPastEnd    = QTextStream::ReadPastEnd,
        ReadCorruptData= QTextStream::ReadCorruptData,
        WriteFailed    = QTextStream::WriteFailed,
    };
    Q_ENUM(Status)

    enum Encoding {
        Utf8    = int(QStringConverter::Utf8),
        Latin1  = int(QStringConverter::Latin1),
        Utf16   = int(QStringConverter::Utf16),
        Utf16LE = int(QStringConverter::Utf16LE),
        Utf16BE = int(QStringConverter::Utf16BE),
        Utf32   = int(QStringConverter::Utf32),
        Utf32LE = int(QStringConverter::Utf32LE),
        Utf32BE = int(QStringConverter::Utf32BE),
    };
    Q_ENUM(Encoding)

private:
    QJSValue    m_device;       // the value a script gave; empty once the device is gone
    QTextStream m_ts;
};
