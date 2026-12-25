#include "js-args.h"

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
