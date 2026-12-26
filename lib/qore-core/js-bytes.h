#pragma once

#include <QByteArray>
#include <QJSValue>
#include <QObject>
#include <QQmlEngine>
#include <QVariant>

#include <optional>

// Bytes on their way in from a script and out to it. Header-only: the `Qore` QML module,
// which runs in any QML host, uses it without linking qore-core.

// The engine `object` belongs to, null for one no engine has seen. Ask the object
// instead of keeping a pointer per thread: a thread can run several engines (a
// host and its Sessions), and an object made in QML never passed through the
// plugin's require() entry point.
inline QQmlEngine* engineOf(const QObject* object)
{
    if (QQmlEngine* engine = qmlEngine(object))            // made in QML
        return engine;
    return qobject_cast<QQmlEngine*>(qjsEngine(object));   // made in JS
}

// Throws in the engine of `self`. A constructor cannot throw, its object has no engine
// yet: then it is a warning, and the object has to refuse its work later.
inline void throwFor(const QObject* self, QJSValue::ErrorType type, const QString& what)
{
    if (QQmlEngine* engine = engineOf(self))
        engine->throwError(type, what);
    else
        qWarning("%s", qPrintable(what));
}

// What a binding returns to a script. V4 hands out a null QByteArray, which is what Qt
// returns when there is nothing to read, as a detached buffer: `new Uint8Array(b)`
// throws (quirk #44).
inline QByteArray toScript(QByteArray bytes)
{
    return bytes.isNull() ? QByteArray("", 0) : bytes;
}

namespace qorejs {

inline std::optional<QByteArray> bufferBytes(const QJSValue& value)
{
    if (!value.isObject())
        return std::nullopt;
    const QVariant v = value.toVariant();
    if (v.metaType().id() != QMetaType::QByteArray)
        return std::nullopt;
    return v.toByteArray();
}

inline std::optional<QByteArray> arrayBytes(const QJSValue& value)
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

} // namespace qorejs

// The bytes behind an ArrayBuffer or a typed array, nothing for any other value.
inline std::optional<QByteArray> bytesOf(const QJSValue& value)
{
    if (!value.isObject() || value.isArray() || value.isCallable())
        return std::nullopt;
    if (auto bytes = qorejs::bufferBytes(value))
        return bytes;
    // A typed array is a window on its buffer.
    const QJSValue length = value.property(QStringLiteral("byteLength"));
    if (!length.isNumber())
        return std::nullopt;
    const auto buffer = qorejs::bufferBytes(value.property(QStringLiteral("buffer")));
    if (!buffer)
        return std::nullopt;
    return buffer->mid(value.property(QStringLiteral("byteOffset")).toInt(), length.toInt());
}

// The same, with everything else as UTF-8 text.
inline QByteArray bytesOrText(const QJSValue& value)
{
    if (auto bytes = bytesOf(value))
        return *bytes;
    return value.toString().toUtf8();
}

// The bytes of an argument: an ArrayBuffer, a typed array, an array of byte values or
// a string (UTF-8). Any other value throws a TypeError in the engine of `self`. Take a
// QJSValue and this instead of a QByteArray parameter: V4 makes an empty one of a typed
// array, without a word.
inline std::optional<QByteArray> bytesArg(const QObject* self, const QJSValue& value)
{
    if (value.isString())
        return value.toString().toUtf8();
    if (auto bytes = value.isArray() ? qorejs::arrayBytes(value) : bytesOf(value))
        return bytes;
    throwFor(self, QJSValue::TypeError,
             QStringLiteral("expected an ArrayBuffer, a typed array, an array of byte "
                            "values (0..255) or a string"));
    return std::nullopt;
}
