#pragma once

#include <QByteArray>
#include <QJSValue>
#include <QObject>
#include <QString>
#include <QtQmlIntegration>

// `Bytes` — host-portable base64/hex/compress helpers. Replaces Python
// `base64`/`binascii`/`zlib` and Node `Buffer.toString('base64')`. V4's
// atob/btoa are string-only and unreliable; binary needs QByteArray ops.
//
// Inputs accept bytes (an ArrayBuffer, a typed array, an array of byte values) or a
// string, and throw a TypeError for anything else; binary outputs come back as an
// ArrayBuffer. Pure QtCore.
//
// NOTE: compress()/uncompress() use Qt's length-prefixed zlib framing — they
// are NOT gzip / raw-zlib-stream compatible with other tools. Use only for
// qorejs<->qorejs round-trips, not interop.
class QoreBytes : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Bytes)
    QML_SINGLETON

public:
    explicit QoreBytes(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE QString    toBase64(const QJSValue& data) const;
    Q_INVOKABLE QString    toHex(const QJSValue& data) const;

    // Decoders are LENIENT (Qt default): invalid base64/hex characters are
    // skipped rather than rejected, so a malformed input yields a best-effort
    // (possibly empty) buffer, not an error. Don't use the result to validate
    // input integrity.
    Q_INVOKABLE QByteArray fromBase64(const QString& b64) const;
    Q_INVOKABLE QByteArray fromHex(const QString& hex) const;

    // Qt-framed zlib (see class note). level: 0-9, or -1 for the zlib default.
    Q_INVOKABLE QByteArray compress(const QJSValue& data, int level = -1) const;
    Q_INVOKABLE QByteArray uncompress(const QJSValue& data) const;
};
