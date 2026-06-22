#include "qore-bytes.h"

QString QoreBytes::toBase64(const QByteArray& data) const
{
    return QString::fromLatin1(data.toBase64());
}

QByteArray QoreBytes::fromBase64(const QString& b64) const
{
    return QByteArray::fromBase64(b64.toLatin1());
}

QString QoreBytes::toHex(const QByteArray& data) const
{
    return QString::fromLatin1(data.toHex());
}

QByteArray QoreBytes::fromHex(const QString& hex) const
{
    return QByteArray::fromHex(hex.toLatin1());
}

QByteArray QoreBytes::compress(const QByteArray& data, int level) const
{
    return qCompress(data, level);
}

QByteArray QoreBytes::uncompress(const QByteArray& data) const
{
    return qUncompress(data);
}
