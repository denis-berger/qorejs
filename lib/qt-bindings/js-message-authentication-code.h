#pragma once

#include <QByteArray>
#include <QJSValue>
#include <QMessageAuthenticationCode>
#include <QObject>
#include <QString>

#include "js-cryptographic-hash.h"

// QMessageAuthenticationCode (HMAC), a value type. The static functions hash() and hashHex() are
// added in register-all.cpp, the algorithms are those of QCryptographicHash.
//
// Without a key there is no result: Qt would take an empty one, and a code made with
// that proves nothing. An empty key that is meant is setKey("").
class JsMessageAuthenticationCode : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE explicit JsMessageAuthenticationCode(const QJSValue& algo)
        : QObject(nullptr), m_algo(JsCryptographicHash::algorithm(algo)),
          m_mac(m_algo.value_or(QCryptographicHash::Sha256)) {}
    Q_INVOKABLE JsMessageAuthenticationCode(const QJSValue& algo, const QJSValue& key)
        : JsMessageAuthenticationCode(algo) { setKey(key); }

    Q_INVOKABLE void       setKey(const QJSValue& key);
    Q_INVOKABLE void       addData(const QJSValue& data);
    Q_INVOKABLE QByteArray result() const;
    Q_INVOKABLE QString    resultHex() const { return QString::fromLatin1(result().toHex()); }
    Q_INVOKABLE void       reset()                         { m_mac.reset(); }

private:
    std::optional<QCryptographicHash::Algorithm> m_algo;
    QMessageAuthenticationCode m_mac;
    bool m_haveKey = false;
};
