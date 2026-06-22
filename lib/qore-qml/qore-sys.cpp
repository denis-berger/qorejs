#include "qore-sys.h"

#include <QCoreApplication>
#include <QDir>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QSysInfo>

qint64 QoreSys::pid() const
{
    return QCoreApplication::applicationPid();
}

QVariantMap QoreSys::env() const
{
    QVariantMap out;
    const auto pe = QProcessEnvironment::systemEnvironment();
    const auto keys = pe.keys();
    for (const QString& k : keys)
        out.insert(k, pe.value(k));
    return out;
}

QString QoreSys::getenv(const QString& key, const QString& def) const
{
    // qEnvironmentVariable() folds set-but-empty into the default; split them
    // so an explicit "" survives and only a genuinely unset var falls back.
    const QByteArray name = key.toLocal8Bit();
    if (!qEnvironmentVariableIsSet(name.constData()))
        return def;
    return qEnvironmentVariable(name.constData());
}

bool QoreSys::setenv(const QString& key, const QString& value) const
{
    return qputenv(key.toLocal8Bit().constData(), value.toLocal8Bit());
}

bool QoreSys::unsetenv(const QString& key) const
{
    return qunsetenv(key.toLocal8Bit().constData());
}

QString QoreSys::cwd() const
{
    return QDir::currentPath();
}

bool QoreSys::chdir(const QString& path) const
{
    return QDir::setCurrent(path);
}

QString QoreSys::which(const QString& name) const
{
    return QStandardPaths::findExecutable(name);
}

QString QoreSys::which(const QString& name, const QStringList& paths) const
{
    return QStandardPaths::findExecutable(name, paths);
}

QString QoreSys::hostname() const
{
    return QSysInfo::machineHostName();
}
