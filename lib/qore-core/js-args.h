#pragma once

#include <QByteArray>
#include <QJSValue>

#include <optional>

class QObject;
class QQmlEngine;

// What a binding needs to know about its caller and its arguments.

// The engine `object` belongs to, null for one no engine has seen. Ask the object
// instead of keeping a pointer per thread: a thread can run several engines (a
// host and its Sessions), and an object made in QML never passed through the
// plugin's require() entry point.
QQmlEngine* engineOf(const QObject* object);

// A port number from a script. One outside 0..65535 throws a RangeError in the
// engine of `self`; the bare cast would turn 70000 into 4464.
std::optional<quint16> portArg(const QObject* self, int port);

// The bytes behind an ArrayBuffer or a typed array, nothing for any other value.
std::optional<QByteArray> bytesOf(const QJSValue& value);

// The same, with everything else as UTF-8 text.
QByteArray bytesOrText(const QJSValue& value);
