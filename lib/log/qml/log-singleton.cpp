#include "log-singleton.h"
#include <qorelog/log-backend.h>   // qobject_cast<LogBackend*>
#include <qorelog/log-core.h>

#include <QJSEngine>   // qjsEngine(this)
#include <QQmlEngine>  // qmlEngine(this) — the engine carrying the session origin
#include "log-callback-backend.h"
#include "log-logger.h"    // complete Logger (QObject subclass) for the QObject* return

using QoreLog::LogBackend;
using QoreLog::LogCore;

namespace {

// The session a QObject belongs to: `logOrigin` on its owning engine. The
// dynamic property is set by the host (qorejs JsSession::setOrigin) — a plain
// property, so the host links nothing of ours. qmlEngine() is a QQmlData
// lookup: null for every plain QObject (host sockets, timers), the owning
// engine for anything a session's document created.
QString qmlOriginOf(const QObject* obj)
{
    const QQmlEngine* e = qmlEngine(obj);
    return e ? e->property("logOrigin").toString() : QString();
}

} // namespace

LogSingleton::LogSingleton(QObject* parent) : QObject(parent)
{
    LogCore::installOnce();   // chains to the host's current handler
    LogCore::setOriginResolver(&qmlOriginOf);
    // Relay the core's main-thread change signal out to QML/JS. Both the core
    // and this singleton live on the main thread, so a direct connection keeps
    // the emit on the main thread.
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
    // qjsEngine(this) is the engine that owns this singleton — the same one the
    // callback came from, and the one its record maps must be built with.
    // Unparented like fileBackend — addBackend() is what makes it permanent.
    return new CallbackBackend(fn, qjsEngine(this));
}

void LogSingleton::inject(const QVariantMap& rec)
{
    LogCore::instance()->inject(QoreLog::logRecordFromMap(rec));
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
    return qmlOriginOf(this);
}
