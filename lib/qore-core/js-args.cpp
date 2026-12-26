#include "js-args.h"

#include <QIODevice>

// -----------------------------------------------------------------------------

std::optional<quint16> portArg(const QObject* self, int port)
{
    if (port >= 0 && port <= 65535)
        return quint16(port);
    throwFor(self, QJSValue::RangeError, QStringLiteral("port out of range: %1").arg(port));
    return std::nullopt;
}

// -----------------------------------------------------------------------------

qint64 readSize(const QIODevice& device, qint64 max)
{
    // More than the device says it has: /proc files and pipes do not know.
    constexpr qint64 kUnknown = 16 << 20;
    return qMin(max, qMax(kUnknown, device.bytesAvailable()));
}

// -----------------------------------------------------------------------------

qint64 writeArg(QIODevice& device, const QJSValue& data)
{
    const auto bytes = bytesArg(&device, data);
    return bytes ? device.write(*bytes) : -1;
}
