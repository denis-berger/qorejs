#include "log-singleton.h"
#include <qorelog/log-backend.h>   // qobject_cast<LogBackend*>
#include <qorelog/log-core.h>

#include <QJSEngine>   // qjsEngine(this)
#include <QQmlEngine>  // qmlEngine(this) — the engine carrying the session origin
#include "log-logger.h"    // complete Logger (QObject subclass) for the QObject* return

LogSingleton::LogSingleton(QObject* parent) : QObject(parent)
{
    LogCore::installOnce();   // chains to the host's current handler
    // Relay the core's main-thread change signal out to QML/JS. Both the core
    // and this singleton live on the main thread, so a direct connection keeps
    // the emit on the main thread.
    QObject::connect(LogCore::instance(), &LogCore::logged,
                     this, &LogSingleton::logged);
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

QObject* LogSingleton::callbackBackend(const QJSValue& fn)
{
    // qjsEngine(this) is the engine that owns this singleton — the same one the
    // callback came from, and the one its record maps must be built with.
    return LogCore::instance()->callbackBackend(fn, qjsEngine(this));
}

void LogSingleton::inject(const QVariantMap& rec)
{
    LogCore::instance()->inject(logRecordFromMap(rec));
}

void LogSingleton::addBackend(QObject* backend)
{
    // qobject_cast validates it's a LogBackend (Q_OBJECT on LogBackend) — a JS
    // caller passing something else is ignored rather than crashing.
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
    // Inert unless a host turned tracking on: without it no record carries an
    // origin, so reporting one here would make an originFilter built on it
    // silently hide everything.
    if (!LogCore::trackingOrigins())
        return {};
    const QQmlEngine* e = qmlEngine(this);
    return e ? e->property("logOrigin").toString() : QString();
}
