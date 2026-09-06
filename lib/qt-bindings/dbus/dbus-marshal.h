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

// True if `name` is a valid D-Bus member name ([A-Za-z_][A-Za-z0-9_]*).
bool isValidMemberName(const QString& name);

// True if `p` is a valid D-Bus object path (leading '/', no empty segments).
bool isValidObjectPath(const QString& p);

// True if `name` is a valid D-Bus interface name: at least two '.'-separated
// segments, each a valid member name.
bool isValidInterfaceName(const QString& name);

} // namespace DbusMarshal
