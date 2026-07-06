#include "log-singleton.h"
#include "log-backend.h"   // qobject_cast<LogBackend*>
#include "log-core.h"
#include "log-logger.h"    // complete Logger (QObject subclass) for the QObject* return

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

QObject* LogSingleton::fileBackend(const QString& path)
{
    return LogCore::instance()->fileBackend(path);
}

void LogSingleton::addBackend(QObject* backend)
{
    // qobject_cast validates it's a LogBackend (Q_OBJECT on LogBackend) — a JS
    // caller passing something else is ignored rather than crashing.
    auto* b = qobject_cast<LogBackend*>(backend);
    if (b)
        LogCore::instance()->addBackend(b);
}
