#pragma once

#include <QByteArray>
#include <QDataStream>
#include <QIODevice>
#include <QObject>

#include "js-args.h"

// QDataStream over bytes of its own, or over some to read:
//
//   var s = new QDataStream();           // big-endian, as in Qt
//   s.writeInt32(0x12345678);
//   var r = new QDataStream(s.bytes());
//   r.readInt32();                       // 0x12345678
//
// Numbers and raw bytes only: the form in which Qt writes a QString or a QList is its own. Past the
// end a number is 0 and status() ReadPastEnd; readBytes() gives what there is.
class JsDataStream : public QObject {
    Q_OBJECT

public:
    // Repeated here: QDataStream is no QObject, there is nothing to inherit an enum from.
    enum ByteOrder { BigEndian = QDataStream::BigEndian, LittleEndian = QDataStream::LittleEndian };
    Q_ENUM(ByteOrder)
    enum Status { Ok = QDataStream::Ok, ReadPastEnd = QDataStream::ReadPastEnd,
                  ReadCorruptData = QDataStream::ReadCorruptData,
                  WriteFailed = QDataStream::WriteFailed };
    Q_ENUM(Status)

    // To write; bytes() has the result.
    Q_INVOKABLE JsDataStream() : QObject(nullptr), m_ds(&m_buf, QIODevice::WriteOnly) {}
    // To read `data`.
    Q_INVOKABLE explicit JsDataStream(const QJSValue& data)
        : QObject(nullptr), m_buf(bytesArg(this, data).value_or(QByteArray())), m_ds(&m_buf, QIODevice::ReadOnly) {}

    // --- byte order ---
    Q_INVOKABLE int byteOrder() const          { return m_ds.byteOrder(); }
    Q_INVOKABLE void setByteOrder(int order)   { m_ds.setByteOrder(static_cast<QDataStream::ByteOrder>(order)); }

    // --- typed reads ---
    Q_INVOKABLE int readInt8()    { qint8 v;   m_ds >> v; return v; }
    Q_INVOKABLE int readUInt8()   { quint8 v;  m_ds >> v; return v; }
    Q_INVOKABLE int readInt16()   { qint16 v;  m_ds >> v; return v; }
    Q_INVOKABLE int readUInt16()  { quint16 v; m_ds >> v; return v; }
    Q_INVOKABLE int readInt32()   { qint32 v;  m_ds >> v; return v; }
    Q_INVOKABLE double readUInt32() { quint32 v; m_ds >> v; return v; }   // uint32 exceeds JS int range
    Q_INVOKABLE double readInt64()  { qint64 v;  m_ds >> v; return v; }   // 64-bit → JS number (double)
    Q_INVOKABLE double readUInt64() { quint64 v; m_ds >> v; return v; }
    Q_INVOKABLE double readFloat()  { float v;   m_ds >> v; return static_cast<double>(v); }
    Q_INVOKABLE double readDouble() { double v;  m_ds >> v; return v; }

    // --- typed writes ---
    Q_INVOKABLE void writeInt8(int v)    { m_ds << static_cast<qint8>(v); }
    Q_INVOKABLE void writeUInt8(int v)   { m_ds << static_cast<quint8>(v); }
    Q_INVOKABLE void writeInt16(int v)   { m_ds << static_cast<qint16>(v); }
    Q_INVOKABLE void writeUInt16(int v)  { m_ds << static_cast<quint16>(v); }
    Q_INVOKABLE void writeInt32(int v)   { m_ds << static_cast<qint32>(v); }
    Q_INVOKABLE void writeUInt32(double v)  { m_ds << static_cast<quint32>(v); }
    Q_INVOKABLE void writeInt64(double v)   { m_ds << static_cast<qint64>(v); }
    Q_INVOKABLE void writeUInt64(double v)  { m_ds << static_cast<quint64>(v); }
    Q_INVOKABLE void writeFloat(double v)   { m_ds << static_cast<float>(v); }
    Q_INVOKABLE void writeDouble(double v)  { m_ds << v; }

    // --- raw bytes ---
    Q_INVOKABLE QByteArray readBytes(int len) {
        // The length often comes out of the data: look before allocating it.
        const qint64 there = qBound(qint64(0), qint64(len), m_ds.device()->bytesAvailable());
        QByteArray b(there, Qt::Uninitialized);
        m_ds.readRawData(b.data(), there);
        if (there < len)
            m_ds.setStatus(QDataStream::ReadPastEnd);
        return toScript(b);
    }
    Q_INVOKABLE int writeBytes(const QJSValue& d) {
        const auto bytes = bytesArg(this, d);
        return bytes ? m_ds.writeRawData(bytes->constData(), bytes->size()) : -1;
    }
    Q_INVOKABLE int skip(int len) { return m_ds.skipRawData(len); }

    // --- position / state ---
    Q_INVOKABLE bool atEnd() const      { return m_ds.atEnd(); }
    Q_INVOKABLE qint64 pos() const      { return m_ds.device()->pos(); }
    Q_INVOKABLE qint64 size() const     { return m_ds.device()->size(); }
    Q_INVOKABLE int status() const      { return m_ds.status(); }
    Q_INVOKABLE void resetStatus()      { m_ds.resetStatus(); }
    Q_INVOKABLE void reset()            { m_ds.device()->seek(0); m_ds.resetStatus(); }
    Q_INVOKABLE QByteArray bytes() const { return toScript(m_buf); }

private:
    QByteArray m_buf;     // declared before m_ds; m_ds attaches to &m_buf
    QDataStream m_ds;
};
