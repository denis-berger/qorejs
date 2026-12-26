#include "qore-crypto.h"

#include "js-bytes.h"

#include <QRandomGenerator>
#include <QUuid>

#include <cstring>

QString QoreCrypto::randomUUID() const
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QByteArray QoreCrypto::randomBytes(int n) const
{
    if (n <= 0)
        return toScript({});
    // QRandomGenerator::fillRange requires a 32/64-bit element type, so fill in
    // 4-byte chunks and copy the remainder rather than over a quint8 buffer.
    QByteArray out(n, Qt::Uninitialized);
    auto* gen = QRandomGenerator::global();
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        const quint32 v = gen->generate();
        std::memcpy(out.data() + i, &v, 4);
    }
    if (i < n) {
        const quint32 v = gen->generate();
        std::memcpy(out.data() + i, &v, n - i);
    }
    return out;
}

qint64 QoreCrypto::randomInt(int hi) const
{
    if (hi <= 0)
        return 0;
    return QRandomGenerator::global()->bounded(quint32(hi));
}

qint64 QoreCrypto::randomInt(int lo, int hi) const
{
    if (hi <= lo)
        return lo;
    return QRandomGenerator::global()->bounded(lo, hi);
}

double QoreCrypto::randomDouble() const
{
    return QRandomGenerator::global()->generateDouble();
}
