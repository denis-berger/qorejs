#include "js-cryptographic-hash.h"

#include <QMetaEnum>

// -----------------------------------------------------------------------------

std::optional<QCryptographicHash::Algorithm>
JsCryptographicHash::algorithm(const QJSValue& value)
{
    const double number = value.isNumber() ? value.toNumber() : -1;
    if (!(number >= 0 && number <= 255) || number != int(number)
        || !QMetaEnum::fromType<QCryptographicHash::Algorithm>().valueToKey(int(number)))
        return std::nullopt;
    const auto algo = QCryptographicHash::Algorithm(int(number));
    if (QCryptographicHash::hashLength(algo) == 0)
        return std::nullopt;
    return algo;
}

// -----------------------------------------------------------------------------

bool JsCryptographicHash::check(const QObject* self,
                                const std::optional<QCryptographicHash::Algorithm>& algo)
{
    if (!algo)
        throwFor(self, QJSValue::TypeError, QStringLiteral("no such hash algorithm"));
    return algo.has_value();
}
