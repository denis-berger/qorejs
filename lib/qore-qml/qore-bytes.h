#pragma once

#include <QByteArray>
#include <QJSValue>
#include <QObject>
#include <QString>
#include <QtQmlIntegration>

// `Bytes`: base64, hex and zlib for binary data, for which V4's atob() and btoa() are no use. Takes
// bytes (an ArrayBuffer, a typed array, an array of byte values) or a string, all else is a TypeError.
// Returns an ArrayBuffer.
class QoreBytes : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Bytes)
    QML_SINGLETON

public:
    explicit QoreBytes(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE QString    toBase64(const QJSValue& data) const;
    Q_INVOKABLE QString    toHex(const QJSValue& data) const;

    // What does not belong there is skipped, as Qt does: no check whether the input is whole.
    Q_INVOKABLE QByteArray fromBase64(const QString& b64) const;
    Q_INVOKABLE QByteArray fromHex(const QString& hex) const;

    // With Qt's length in front, so not for the gzip or zlib of other programs. level 0-9, or -1 for
    // the default of zlib.
    Q_INVOKABLE QByteArray compress(const QJSValue& data, int level = -1) const;
    Q_INVOKABLE QByteArray uncompress(const QJSValue& data) const;
};
