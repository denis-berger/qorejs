#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QtQmlIntegration>

// `Crypto`: UUIDs and the random numbers of the operating system, good for keys, unlike Math.random().
class QoreCrypto : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Crypto)
    QML_SINGLETON

public:
    explicit QoreCrypto(QObject* parent = nullptr) : QObject(parent) {}

    // RFC 4122, version 4, without braces.
    Q_INVOKABLE QString randomUUID() const;

    // Empty for n <= 0.
    Q_INVOKABLE QByteArray randomBytes(int n) const;

    // In [lo, hi), with one argument in [0, hi). Bounds end at +-2^53, the integers a JS number has.
    Q_INVOKABLE qint64 randomInt(double hi) const;
    Q_INVOKABLE qint64 randomInt(double lo, double hi) const;

    // In [0, 1).
    Q_INVOKABLE double randomDouble() const;
};
