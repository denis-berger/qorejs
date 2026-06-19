#pragma once

#include <QIODevice>
#include <QJSEngine>
#include <QObject>
#include <QStringConverter>
#include <QTextStream>

// JS-facing wrapper for QTextStream. QTextStream is not a QIODevice — it
// operates on one. Takes a QObject* in the constructor (V4 quirk #12 — can't
// pass wrapper-typed refs); casts to QIODevice* at runtime.
// The device is parented to this stream to prevent V4 GC from collecting it
// while the stream holds a raw pointer through m_ts.
class JsTextStream : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE explicit JsTextStream(QObject* device) : QObject(nullptr) {
        auto* io = qobject_cast<QIODevice*>(device);
        if (!io) {
            auto eng = qjsEngine(this);
            if (eng) eng->throwError(
                QJSValue::TypeError,
                QStringLiteral("QTextStream requires a QIODevice argument"));
            return;
        }
        m_ts.setDevice(io);
        device->setParent(this);
    }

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
    Q_INVOKABLE void     setEncoding(int enc)  { m_ts.setEncoding(QStringConverter::Encoding(enc)); }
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
    QTextStream m_ts;
};
