#pragma once

#include <QByteArray>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QString>
#include <QVariant>
#include <QVariantList>

// Shared by the BlueZ D-Bus elements (LEAdvertisement, GattServer,
// PairingAgent): they export BlueZ's interfaces over QtDBus themselves —
// Qt Bluetooth has no PHY, no GATT server events and no pairing agent.
namespace BluezUtil {

// What a plain string means as bytes: hex (advertising payloads — the form
// the scanner reports) or UTF-8 text (GATT values).
enum class StringBytes { Hex, Utf8 };

// Bytes from what QML / JS hands over: an ArrayBuffer (QByteArray), a typed
// array (inside a QVariantMap it arrives as { "0": b0, ... }), an array of
// byte values, or a string per `strings`.
bool toBytes(const QVariant& in, StringBytes strings, QByteArray* out, QString* err);

// "fff0" / "0000fff0" / "0xfff0" / "{...}" -> the full lower-case 128-bit
// UUID; empty when it is not a UUID.
QString fullUuid(const QString& uuid);

// "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF" -> "AA:BB:CC:DD:EE:FF"; "" else.
QString addressOf(const QString& devicePath);

// "session" (tests only — BlueZ's system-bus policy refuses a user's calls
// to exported BlueZ interfaces) or the system bus.
QDBusConnection busFor(const QString& name);

// Answers a call to an exported object with values, or with an error by name. Sends
// nothing when the caller wants no answer, as BlueZ with its notices (Cancel, Release,
// DisplayPasskey, ...): the bus would drop it and log it as rejected.
void answer(const QDBusConnection& conn, const QDBusMessage& call, const QVariantList& values = {});
void refuse(const QDBusConnection& conn, const QDBusMessage& call, const QString& errName,
            const QString& text);

} // namespace BluezUtil
