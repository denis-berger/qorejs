#pragma once

#include <QDBusConnection>
#include <QString>

// The bus a script names, "session" or "system". Any other name gives a connection
// that is not connected, with the reason in `err`. Nothing else may touch
// sessionBus(): a target that has only a system bus would look for a session bus.
inline QDBusConnection busNamed(const QString& name, QString* err)
{
    err->clear();
    if (name == QLatin1String("session"))
        return QDBusConnection::sessionBus();
    if (name == QLatin1String("system"))
        return QDBusConnection::systemBus();
    *err = QStringLiteral("'%1' is not a bus: use \"session\" or \"system\"").arg(name);
    return QDBusConnection(QString());
}
