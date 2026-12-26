#include "qore-crypto.h"

#include "js-bytes.h"

#include <QRandomGenerator>
#include <QUuid>
#include <QVarLengthArray>
#include <QtNumeric>

namespace {

// Of the operating system. QRandomGenerator::global() is a Mersenne Twister: who has seen
// 624 numbers of it knows all others, before and after.
QRandomGenerator* generator()
{
    return QRandomGenerator::system();
}

qint64 toInteger(double value)
{
    constexpr double kLargest = 9007199254740992.0;   // 2^53
    return qIsNaN(value) ? 0 : qint64(qBound(-kLargest, value, kLargest));
}

} // namespace

QString QoreCrypto::randomUUID() const
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QByteArray QoreCrypto::randomBytes(int n) const
{
    if (n <= 0)
        return toScript({});
    // fillRange() wants whole numbers.
    QVarLengthArray<quint32, 64> words(n / 4 + 1);
    generator()->fillRange(words.data(), words.size());
    return QByteArray(reinterpret_cast<const char*>(words.constData()), n);
}

qint64 QoreCrypto::randomInt(double hi) const
{
    return randomInt(0, hi);
}

qint64 QoreCrypto::randomInt(double lo, double hi) const
{
    const qint64 from = toInteger(lo), to = toInteger(hi);
    return to <= from ? from : generator()->bounded(from, to);
}

double QoreCrypto::randomDouble() const
{
    return generator()->generateDouble();
}
