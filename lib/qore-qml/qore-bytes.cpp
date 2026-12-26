#include "qore-bytes.h"

#include "js-bytes.h"

QString QoreBytes::toBase64(const QJSValue& data) const
{
    const auto bytes = bytesArg(this, data);
    return bytes ? QString::fromLatin1(bytes->toBase64()) : QString();
}

QByteArray QoreBytes::fromBase64(const QString& b64) const
{
    return toScript(QByteArray::fromBase64(b64.toLatin1()));
}

QString QoreBytes::toHex(const QJSValue& data) const
{
    const auto bytes = bytesArg(this, data);
    return bytes ? QString::fromLatin1(bytes->toHex()) : QString();
}

QByteArray QoreBytes::fromHex(const QString& hex) const
{
    return toScript(QByteArray::fromHex(hex.toLatin1()));
}

QByteArray QoreBytes::compress(const QJSValue& data, int level) const
{
    const auto bytes = bytesArg(this, data);
    return bytes ? qCompress(*bytes, level) : QByteArray();
}

QByteArray QoreBytes::uncompress(const QJSValue& data) const
{
    const auto bytes = bytesArg(this, data);
    return toScript(bytes ? qUncompress(*bytes) : QByteArray());
}
