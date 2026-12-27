#pragma once

#include <QJSValue>
#include <QVariant>

class QJSEngine;

// Shared QVariant <-> JS marshaling for the DBus bindings, for calls, exported
// methods and properties, and signals.
namespace DbusMarshal {

// QVariant -> QJSValue. Decodes the plain scalar metatypes plus the D-Bus
// value types (QDBusArgument containers, object paths, signatures, variants).
QJSValue convertVariant(QJSEngine* engine, const QVariant& v);

// JS value -> QVariant for ONE single-char D-Bus type code. Supported codes:
// b y n q i u x t d s o g. Returns false and fills `err` on a type
// mismatch, a non-integral or out-of-range number for an integer code, or an
// invalid object path/signature.
// Integer codes are NEVER rounded (a JS 1.5 for 'u' is an error, not 2).
bool jsValueToArgument(const QJSValue& v, QChar dbusType,
                       QVariant* out, QString* err);

// Split a signature into its complete types ("iiussssqaay" -> i i u s s s
// s q aay). False with `err` on a malformed signature and on a unix fd ('h').
bool splitSignature(const QString& sig, QStringList* types, QString* err);

// JS value -> QVariant for ONE complete D-Bus type, containers included:
// arrays (`a<T>` from a JS array; `ay` also from bytes or a string, sent as
// UTF-8), dicts (`a{KV}` from a JS object) and structs (`(...)` from
// a JS array). Array/dict elements must be a type Qt has a metatype for
// (every scalar, `ay`, `as`, `ao`, `a{sv}`, `aay`, `av` ...): an array of
// structs is refused with a message saying so. Scalars as jsValueToArgument. A `v`
// holds the value of a QDBusVariant as the type it names (js-dbus-variant.h), any other
// value as naturalArgument sends it.
bool encodeArgument(const QJSValue& v, const QString& completeType,
                    QVariant* out, QString* err);

// JS value -> QVariant of its natural type, for a call without a signature: bool,
// number (i or d), string, bytes (ay), array (av), object (a{sv}), QDBusVariant (v), and
// what else Qt has a D-Bus form for (a Date). False with `err` for anything without one, at any
// depth: libdbus aborts the process over a dict entry left without its value.
bool naturalArgument(const QJSValue& v, QVariant* out, QString* err);

// The arguments of a call or a signal: a JS array with one element for each complete type
// of `signature`, or with any for a null one (natural types). Anything else than an array
// is one argument, undefined and null are none. `err` says which argument it was.
bool encodeArguments(const QJSValue& args, const QString& signature, QVariantList* out,
                     QString* err);

// True if `name` is a valid D-Bus bus name, well-known or unique (":1.5").
bool isValidBusName(const QString& name);

// True if `name` is a valid D-Bus member name ([A-Za-z_][A-Za-z0-9_]*).
bool isValidMemberName(const QString& name);

// True if `p` is a valid D-Bus object path (leading '/', no empty segments).
bool isValidObjectPath(const QString& p);

// True if `name` is a valid D-Bus interface name: at least two '.'-separated
// segments, each a valid member name.
bool isValidInterfaceName(const QString& name);

} // namespace DbusMarshal
