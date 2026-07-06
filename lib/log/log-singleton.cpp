#include "log-singleton.h"
#include "log-core.h"
#include "log-logger.h"   // complete Logger (QObject subclass) for the QObject* return

LogSingleton::LogSingleton(QObject* parent) : QObject(parent)
{
    LogCore::installOnce();   // chains to the host's current handler
}

QObject* LogSingleton::get(const QString& name)
{
    return LogCore::instance()->logger(name);
}

void LogSingleton::setRules(const QString& line)
{
    LogCore::instance()->setRules(line);
}

QVariantList LogSingleton::history()
{
    return LogCore::instance()->history();
}
