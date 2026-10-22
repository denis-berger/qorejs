#include "log-singleton.h"
#include <qorelog/log-backend.h>
#include <qorelog/log-core.h>

#include <QJSEngine>
#include <QQmlEngine>
#include "log-callback-backend.h"
#include "log-logger.h"

using QoreLog::LogBackend;
using QoreLog::LogCore;

namespace {

// `logOrigin` on the object's QML engine (set by the host); plain QObjects
// have none.
QString qmlOriginOf(const QObject* obj)
{
    const QQmlEngine* e = qmlEngine(obj);
    return e ? e->property("logOrigin").toString() : QString();
}

} // namespace

LogSingleton::LogSingleton(QObject* parent) : QObject(parent)
{
    LogCore::installOnce();
    LogCore::setOriginResolver(&qmlOriginOf);
    QObject::connect(LogCore::instance(), &LogCore::logged,
                     this, &LogSingleton::logged);
}

QObject* LogSingleton::get(const QString& name)
{
    return Logger::forName(name);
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

QObject* LogSingleton::callbackBackend(const QJSValue& fn)
{
    return new CallbackBackend(fn, qjsEngine(this));
}

void LogSingleton::inject(const QVariantMap& rec)
{
    LogCore::instance()->inject(QoreLog::logRecordFromMap(rec));
}

void LogSingleton::addBackend(QObject* backend)
{
    auto* b = qobject_cast<LogBackend*>(backend);
    if (b)
        LogCore::instance()->addBackend(b);
}

void LogSingleton::removeBackend(QObject* backend)
{
    auto* b = qobject_cast<LogBackend*>(backend);
    if (b)
        LogCore::instance()->removeBackend(b);
}

void LogSingleton::muteChain(bool m)
{
    LogCore::instance()->setMuteChain(m);
}

void LogSingleton::trackOrigins(bool on)
{
    LogCore::instance()->setTrackOrigins(on);
}

QString LogSingleton::origin() const
{
    // With tracking off records carry no origin; a filter on this would hide all.
    if (!LogCore::trackingOrigins())
        return {};
    return qmlOriginOf(this);
}
