#pragma once

#include <QBluetoothAddress>
#include <QByteArray>
#include <QJSValue>
#include <QString>

#include <optional>

class QObject;

// What the classes of the central share. Each throws a TypeError in the engine of
// `self` when it returns nothing.
namespace CentralUtil {

// A local adapter's address; "" is the default adapter.
std::optional<QBluetoothAddress> adapterArg(const QObject* self, const QString& address);

void throwTypeError(const QObject* self, const QString& message);

// `owner` has no use for `child` any more, a script may have: it lives on until the
// garbage collector finds nobody holding it.
void leaveToScript(const QObject* owner, QObject* child);

} // namespace CentralUtil
