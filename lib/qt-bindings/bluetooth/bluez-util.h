#pragma once

#include <QByteArray>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QString>
#include <QVariant>
#include <QVariantList>

// Shared by the elements that export BlueZ's interfaces themselves (JsBluezObject): Qt Bluetooth has
// no PHY, no events of a GATT server and no pairing agent.
namespace BluezUtil {

// What a string means as bytes: hex, as the scanner reports payloads, or UTF-8 (GATT values).
enum class StringBytes { Hex, Utf8 };

// From an ArrayBuffer, a typed array (which arrives in a QVariantMap as { "0": b0, ... }), an array
// of byte values, or a string.
bool toBytes(const QVariant& in, StringBytes strings, QByteArray* out, QString* err);

// "fff0", "0xfff0", "0000fff0" or "{...}" as the full lower-case UUID; "" when it is none.
QString fullUuid(const QString& uuid);

QString addressOf(const QString& devicePath);

// "session" is for tests: BlueZ's policy on the system bus lets no user call exported BlueZ
// interfaces.
QDBusConnection busFor(const QString& name);

// Values, or an error by name. Sends nothing when the caller wants no answer, as BlueZ with its
// notices (Cancel, Release, DisplayPasskey): the bus would drop it and log it as rejected.
void answer(const QDBusConnection& conn, const QDBusMessage& call, const QVariantList& values = {});
void refuse(const QDBusConnection& conn, const QDBusMessage& call, const QString& errName,
            const QString& text);

} // namespace BluezUtil
