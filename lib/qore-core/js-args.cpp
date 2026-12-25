#include "js-args.h"

#include <QIODevice>
#include <QQmlEngine>
#include <QVariant>

// -----------------------------------------------------------------------------

QQmlEngine* engineOf(const QObject* object)
{
    if (QQmlEngine* engine = qmlEngine(object))      // made in QML
        return engine;
    return qobject_cast<QQmlEngine*>(qjsEngine(object));   // made in JS
}

// -----------------------------------------------------------------------------

std::optional<quint16> portArg(const QObject* self, int port)
{
    if (port >= 0 && port <= 65535)
        return quint16(port);
    const QString what = QStringLiteral("port out of range: %1").arg(port);
    if (QQmlEngine* engine = engineOf(self))
        engine->throwError(QJSValue::RangeError, what);
    else
        qWarning("%s", qPrintable(what));
    return std::nullopt;
}

// -----------------------------------------------------------------------------

static std::optional<QByteArray> bufferBytes(const QJSValue& value)
{
    if (!value.isObject())
        return std::nullopt;
    const QVariant v = value.toVariant();
    if (v.metaType().id() != QMetaType::QByteArray)
        return std::nullopt;
    return v.toByteArray();
}

std::optional<QByteArray> bytesOf(const QJSValue& value)
{
    if (!value.isObject() || value.isArray() || value.isCallable())
        return std::nullopt;
    if (auto bytes = bufferBytes(value))
        return bytes;
    // A typed array is a window on its buffer.
    const QJSValue length = value.property(QStringLiteral("byteLength"));
    if (!length.isNumber())
        return std::nullopt;
    const auto buffer = bufferBytes(value.property(QStringLiteral("buffer")));
    if (!buffer)
        return std::nullopt;
    return buffer->mid(value.property(QStringLiteral("byteOffset")).toInt(), length.toInt());
}

// -----------------------------------------------------------------------------

QByteArray bytesOrText(const QJSValue& value)
{
    if (auto bytes = bytesOf(value))
        return *bytes;
    return value.toString().toUtf8();
}

// -----------------------------------------------------------------------------

static std::optional<QByteArray> arrayBytes(const QJSValue& value)
{
    const quint32 length = value.property(QStringLiteral("length")).toUInt();
    QByteArray bytes;
    for (quint32 i = 0; i < length; ++i) {
        const QJSValue item = value.property(i);
        const double number = item.isNumber() ? item.toNumber() : -1;
        if (!(number >= 0 && number <= 255) || number != int(number))
            return std::nullopt;
        bytes.append(char(int(number)));
    }
    return bytes;
}

std::optional<QByteArray> bytesArg(const QObject* self, const QJSValue& value)
{
    if (value.isString())
        return value.toString().toUtf8();
    if (auto bytes = value.isArray() ? arrayBytes(value) : bytesOf(value))
        return bytes;
    const QString what = QStringLiteral("expected an ArrayBuffer, a typed array, an array of "
                                        "byte values (0..255) or a string");
    if (QQmlEngine* engine = engineOf(self))
        engine->throwError(QJSValue::TypeError, what);
    else
        qWarning("%s", qPrintable(what));
    return std::nullopt;
}

// -----------------------------------------------------------------------------

qint64 readSize(const QIODevice& device, qint64 max)
{
    // More than the device says it has: /proc files and pipes do not know.
    constexpr qint64 kUnknown = 16 << 20;
    return qMin(max, qMax(kUnknown, device.bytesAvailable()));
}
