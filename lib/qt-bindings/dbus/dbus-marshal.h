#pragma once

#include <QJSValue>
#include <QVariant>

class QJSEngine;

// Shared QVariant <-> JS marshaling for the DBus bindings. The decode side
// (wire -> JS) is used by both QDBusInterface replies and service-side
// inbound method arguments; the encode side (JS -> wire) is used by the
// service-side export for reply values.
namespace DbusMarshal {

// QVariant -> QJSValue. Decodes the plain scalar metatypes plus the D-Bus
// value types (QDBusArgument containers, object paths, signatures, variants).
QJSValue convertVariant(QJSEngine* engine, const QVariant& v);

// JS value -> QVariant for ONE single-char D-Bus type code. Supported codes:
// b y n q i u x t d s o g v. Returns false and fills `err` on a type
// mismatch, a non-integral or out-of-range number for an integer code, an
// invalid object path/signature, or an unsupported variant payload.
// Integer codes are NEVER rounded (a JS 1.5 for 'u' is an error, not 2).
bool jsValueToArgument(const QJSValue& v, QChar dbusType,
                       QVariant* out, QString* err);

// True when every char of `sig` is a supported single-char code. Container
// starts ('a', '(', '{') and 'h' (unix fd) are rejected with a message
// saying so — v1 of the service-side export is scalar-only.
bool isSupportedSignature(const QString& sig, QString* whyNot);

// Split a signature into its complete types ("iiussssqaay" -> i i u s s s
// s q aay). False with `err` on a malformed signature.
bool splitSignature(const QString& sig, QStringList* types, QString* err);

// JS value -> QVariant for ONE complete D-Bus type, containers included:
// arrays (`a<T>` from a JS array; `ay` also from an ArrayBuffer or a string,
// sent as UTF-8), dicts (`a{KV}` from a JS object) and structs (`(...)` from
// a JS array). Array/dict elements must be a type Qt has a metatype for
// (every scalar, `ay`, `as`, `ao`, `a{sv}`, `aay`, `av` ...): an array of
// structs is refused with a message saying so. Scalars as jsValueToArgument.
bool encodeArgument(const QJSValue& v, const QString& completeType,
                    QVariant* out, QString* err);

// JS value -> QVariant of its natural type, for a call without a signature: bool,
// number (i or d), string, bytes (ay), array (av), object (a{sv}), and what else Qt
// has a D-Bus form for (a Date). False with `err` for anything without one, at any
// depth: libdbus aborts the process over a dict entry left without its value.
bool naturalArgument(const QJSValue& v, QVariant* out, QString* err);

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
