#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QtQmlIntegration>

// `Crypto` — host-portable UUID + secure-random singleton. Replaces Python
// `uuid`/`secrets`/`random` and Node `crypto.randomUUID`/`randomBytes`.
// V4 only has Math.random (not crypto-grade, no bytes); the random numbers of the
// operating system fill the gap. Pure QtCore.
class QoreCrypto : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Crypto)
    QML_SINGLETON

public:
    explicit QoreCrypto(QObject* parent = nullptr) : QObject(parent) {}

    // RFC 4122 v4 UUID without surrounding braces (e.g. "10b6...-...").
    Q_INVOKABLE QString randomUUID() const;

    // n random bytes, good for keys and tokens, as an ArrayBuffer (QByteArray
    // auto-converts). Returns an empty buffer for n <= 0.
    Q_INVOKABLE QByteArray randomBytes(int n) const;

    // Uniform random integer in [lo, hi). With one argument, [0, hi).
    // Bounds are clamped to +-2^53, the integers that a JS number has.
    Q_INVOKABLE qint64 randomInt(double hi) const;
    Q_INVOKABLE qint64 randomInt(double lo, double hi) const;

    // Uniform double in [0, 1) (crypto-grade; unlike Math.random).
    Q_INVOKABLE double randomDouble() const;
};
