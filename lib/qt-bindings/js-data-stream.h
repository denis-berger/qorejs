#pragma once

#include <QByteArray>
#include <QDataStream>
#include <QIODevice>
#include <QObject>

// `QDataStream` — typed, endian-aware binary pack/unpack (Python `struct`,
// Node `Buffer` typed reads). QtCore only. Wraps QDataStream over a backing
// QByteArray; ArrayBuffer <-> QByteArray auto-converts at the V4 boundary.
//
//   // Pack (network/big-endian by default):
//   var s = new QDataStream();
//   s.writeInt32(0x12345678);
//   s.writeDouble(3.14);
//   var buf = s.bytes();                 // ArrayBuffer
//
//   // Unpack:
//   var r = new QDataStream(buf);
//   r.readInt32();                       // 0x12345678
//   r.readDouble();                      // 3.14
//
// Only the PRIMITIVE typed ops are exposed — not QDataStream's Qt-framed
// `operator<<` on QString/QList/etc (its default serialization is a Qt-private
// wire format, useless for interop). Strings = write a length + raw bytes.
// Byte order mirrors QDataStream::ByteOrder (BigEndian=0/LittleEndian=1); the
// default is big-endian (network order). On a read past end the value comes
// back 0 and status() flips to ReadPastEnd — check atEnd()/status().
class JsDataStream : public QObject {
    Q_OBJECT

public:
    // QDataStream::ByteOrder mirrored (quirk #1 — inherited enums don't
    // propagate through newQMetaObject). Values: BigEndian=0, LittleEndian=1.
    enum ByteOrder { BigEndian = QDataStream::BigEndian, LittleEndian = QDataStream::LittleEndian };
    Q_ENUM(ByteOrder)
    // QDataStream::Status mirrored.
    enum Status { Ok = QDataStream::Ok, ReadPastEnd = QDataStream::ReadPastEnd,
                  ReadCorruptData = QDataStream::ReadCorruptData,
                  WriteFailed = QDataStream::WriteFailed };
    Q_ENUM(Status)

    // Write mode — append typed values; bytes() yields the buffer.
    Q_INVOKABLE JsDataStream() : QObject(nullptr), m_ds(&m_buf, QIODevice::WriteOnly) {}
    // Read mode — parse the given buffer (ArrayBuffer auto-converts).
    Q_INVOKABLE explicit JsDataStream(const QByteArray& data)
        : QObject(nullptr), m_buf(data), m_ds(&m_buf, QIODevice::ReadOnly) {}

    // --- byte order ---
    Q_INVOKABLE int byteOrder() const          { return m_ds.byteOrder(); }
    Q_INVOKABLE void setByteOrder(int order)   { m_ds.setByteOrder(static_cast<QDataStream::ByteOrder>(order)); }

    // --- typed reads (0 + ReadPastEnd status past end) ---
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
        QByteArray b(len, '\0');
        if (len > 0) m_ds.readRawData(b.data(), len);
        return b;
    }
    Q_INVOKABLE int writeBytes(const QByteArray& d) { return m_ds.writeRawData(d.constData(), d.size()); }
    Q_INVOKABLE int skip(int len) { return m_ds.skipRawData(len); }

    // --- position / state ---
    Q_INVOKABLE bool atEnd() const      { return m_ds.atEnd(); }
    Q_INVOKABLE qint64 pos() const      { return m_ds.device()->pos(); }
    Q_INVOKABLE qint64 size() const     { return m_ds.device()->size(); }
    Q_INVOKABLE int status() const      { return m_ds.status(); }
    Q_INVOKABLE void resetStatus()      { m_ds.resetStatus(); }
    Q_INVOKABLE void reset()            { m_ds.device()->seek(0); m_ds.resetStatus(); }
    Q_INVOKABLE QByteArray bytes() const { return m_buf; }

private:
    QByteArray m_buf;     // declared before m_ds; m_ds attaches to &m_buf
    QDataStream m_ds;
};
