#pragma once

#include <QJSValue>
#include <QVariant>

class QJSEngine;

// Values between JS and D-Bus, for calls, exported objects and signals.
namespace DbusMarshal {

// The plain types, and what Qt has for D-Bus: QDBusArgument containers, paths, signatures, variants.
QJSValue convertVariant(QJSEngine* engine, const QVariant& v);

// For one basic type (b y n q i u x t d s o g). A number is never rounded: 1.5 for a 'u' is an
// error, as is one out of range. False with `err`.
bool jsValueToArgument(const QJSValue& v, QChar dbusType,
                       QVariant* out, QString* err);

// Into complete types: "iiaay" -> i i aay. False with `err` if malformed, and for a unix fd ('h').
bool splitSignature(const QString& sig, QStringList* types, QString* err);

// For one complete D-Bus type, containers included: arrays from a JS array (`ay` also from bytes or
// a string, as UTF-8), dicts from an object, structs from an array. Qt needs a metatype for the
// elements of an array or a dict, so an array of structs is refused. In a `v` a QDBusVariant is sent
// as the type it names (js-dbus-variant.h), any other value as naturalArgument() does it.
bool encodeArgument(const QJSValue& v, const QString& completeType,
                    QVariant* out, QString* err);

// Without a signature: bool, number (i or d), string, bytes (ay), array (av), object (a{sv}),
// QDBusVariant (v), and what else Qt has a D-Bus form for (a Date). False with `err` for anything
// without one, at any depth: libdbus aborts the process over a dict entry without its value.
bool naturalArgument(const QJSValue& v, QVariant* out, QString* err);

// The arguments of a call or a signal: a JS array with one element for each complete type
// of `signature`, or with any for a null one (natural types). Anything else than an array
// is one argument, undefined and null are none. `err` says which argument it was.
bool encodeArguments(const QJSValue& args, const QString& signature, QVariantList* out,
                     QString* err);

// A name on the bus, well-known or unique (":1.5").
bool isValidBusName(const QString& name);

bool isValidMemberName(const QString& name);

bool isValidObjectPath(const QString& p);

bool isValidInterfaceName(const QString& name);

} // namespace DbusMarshal
