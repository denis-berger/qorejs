#include "central-util.h"

#include "bluez-util.h"
#include "js-args.h"

#include <QQmlEngine>
#include <QVariant>

namespace CentralUtil {

void throwTypeError(const QObject* self, const QString& message)
{
    if (QQmlEngine* engine = engineOf(self))
        engine->throwError(QJSValue::TypeError, message);
    else
        qWarning("%s", qPrintable(message));
}

std::optional<QByteArray> bytesArg(const QObject* self, const QJSValue& value)
{
    if (auto bytes = bytesOf(value))
        return bytes;
    QByteArray bytes;
    QString err = QStringLiteral("expected an ArrayBuffer, a typed array, an array of byte "
                                 "values or a string");
    if ((value.isString() || value.isArray())
        && BluezUtil::toBytes(value.toVariant(), BluezUtil::StringBytes::Utf8, &bytes, &err))
        return bytes;
    throwTypeError(self, QStringLiteral("value to write: ") + err);
    return std::nullopt;
}

std::optional<QBluetoothAddress> adapterArg(const QObject* self, const QString& address)
{
    const QBluetoothAddress adapter(address);
    if (address.isEmpty() || !adapter.isNull())
        return adapter;
    throwTypeError(self, QStringLiteral("not the address of an adapter: \"%1\"").arg(address));
    return std::nullopt;
}

void leaveToScript(const QObject* owner, QObject* child)
{
    QQmlEngine* engine = engineOf(owner);
    if (!engine) {
        child->deleteLater();       // no script has seen it either
        return;
    }
    child->setParent(nullptr);
    QQmlEngine::setObjectOwnership(child, QQmlEngine::JavaScriptOwnership);
    engine->newQObject(child);      // only what has a wrapper is ever collected
}

} // namespace CentralUtil
