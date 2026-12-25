#pragma once

#include <QByteArray>
#include <QJSValue>
#include <QMessageAuthenticationCode>
#include <QObject>
#include <QString>

// JS-facing wrapper for QMessageAuthenticationCode (HMAC). Same shape as
// JsCryptographicHash: incremental (new QMessageAuthenticationCode(algo, key) +
// addData + result) and one-shot QMessageAuthenticationCode.hash(msg, key, algo)
// / .hashHex(...), installed as JS properties by register-all.cpp (V4 does not
// dispatch Q_INVOKABLE statics through newQMetaObject). The algorithm values ARE
// QCryptographicHash's — pass QCryptographicHash.Sha256.
//
// Without a key there is no result: Qt would take an empty one, and a code made with
// that proves nothing. An empty key that is meant is setKey("").
class JsMessageAuthenticationCode : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE explicit JsMessageAuthenticationCode(int algo)
        : QObject(nullptr), m_mac(QCryptographicHash::Algorithm(algo)) {}
    Q_INVOKABLE JsMessageAuthenticationCode(int algo, const QJSValue& key)
        : JsMessageAuthenticationCode(algo) { setKey(key); }

    Q_INVOKABLE void       setKey(const QJSValue& key);
    Q_INVOKABLE void       addData(const QJSValue& data);
    Q_INVOKABLE QByteArray result() const;
    Q_INVOKABLE QString    resultHex() const { return QString::fromLatin1(result().toHex()); }
    Q_INVOKABLE void       reset()                         { m_mac.reset(); }

private:
    QMessageAuthenticationCode m_mac;
    bool m_haveKey = false;
};
