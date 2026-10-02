#pragma once

#include <QByteArray>
#include <QMessageAuthenticationCode>
#include <QObject>
#include <QString>

// JS-facing wrapper for QMessageAuthenticationCode (HMAC). Same shape as
// JsCryptographicHash: incremental (new QMessageAuthenticationCode(algo, key) +
// addData + result) and one-shot QMessageAuthenticationCode.hash(msg, key, algo)
// / .hashHex(...), installed as JS properties by register-all.cpp (V4 does not
// dispatch Q_INVOKABLE statics through newQMetaObject). The algorithm values ARE
// QCryptographicHash's — pass QCryptographicHash.Sha256.
class JsMessageAuthenticationCode : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE explicit JsMessageAuthenticationCode(int algo)
        : QObject(nullptr), m_mac(QCryptographicHash::Algorithm(algo)) {}
    Q_INVOKABLE JsMessageAuthenticationCode(int algo, const QByteArray& key)
        : QObject(nullptr), m_mac(QCryptographicHash::Algorithm(algo), key) {}

    Q_INVOKABLE void       setKey(const QByteArray& key)   { m_mac.setKey(key); }
    Q_INVOKABLE void       addData(const QByteArray& data) { m_mac.addData(data); }
    Q_INVOKABLE QByteArray result() const                  { return m_mac.result(); }
    Q_INVOKABLE QString    resultHex() const
        { return QString::fromLatin1(m_mac.result().toHex()); }
    Q_INVOKABLE void       reset()                         { m_mac.reset(); }

private:
    QMessageAuthenticationCode m_mac;
};
