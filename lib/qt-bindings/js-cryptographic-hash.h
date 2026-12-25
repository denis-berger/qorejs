#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QJSValue>
#include <QObject>
#include <QString>

#include "js-args.h"

// JS-facing wrapper for QCryptographicHash. Supports both incremental usage
// (new QCryptographicHash(algo) + addData + result) and one-shot usage via
// QCryptographicHash.hash / QCryptographicHash.hashHex which are installed
// as JS properties by register-all.cpp because V4 does not dispatch
// Q_INVOKABLE static methods through newQMetaObject().
class JsCryptographicHash : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE explicit JsCryptographicHash(int algo)
        : QObject(nullptr), m_hash(QCryptographicHash::Algorithm(algo)) {}

    Q_INVOKABLE void       addData(const QJSValue& data) {
        if (const auto bytes = bytesArg(this, data))
            m_hash.addData(*bytes);
    }
    Q_INVOKABLE QByteArray result() const                  { return m_hash.result(); }
    Q_INVOKABLE QString    resultHex() const
        { return QString::fromLatin1(m_hash.result().toHex()); }
    Q_INVOKABLE void       reset()                         { m_hash.reset(); }

    enum Algorithm {
        Md4        = QCryptographicHash::Md4,
        Md5        = QCryptographicHash::Md5,
        Sha1       = QCryptographicHash::Sha1,
        Sha224     = QCryptographicHash::Sha224,
        Sha256     = QCryptographicHash::Sha256,
        Sha384     = QCryptographicHash::Sha384,
        Sha512     = QCryptographicHash::Sha512,
        Sha3_224   = QCryptographicHash::Sha3_224,
        Sha3_256   = QCryptographicHash::Sha3_256,
        Sha3_384   = QCryptographicHash::Sha3_384,
        Sha3_512   = QCryptographicHash::Sha3_512,
        Keccak_224 = QCryptographicHash::Keccak_224,
        Keccak_256 = QCryptographicHash::Keccak_256,
        Keccak_384 = QCryptographicHash::Keccak_384,
        Keccak_512 = QCryptographicHash::Keccak_512,
        Blake2b_160= QCryptographicHash::Blake2b_160,
        Blake2b_256= QCryptographicHash::Blake2b_256,
        Blake2b_384= QCryptographicHash::Blake2b_384,
        Blake2b_512= QCryptographicHash::Blake2b_512,
        Blake2s_128= QCryptographicHash::Blake2s_128,
        Blake2s_160= QCryptographicHash::Blake2s_160,
        Blake2s_224= QCryptographicHash::Blake2s_224,
        Blake2s_256= QCryptographicHash::Blake2s_256,
    };
    Q_ENUM(Algorithm)

private:
    QCryptographicHash m_hash;
};
