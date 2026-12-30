#include "log-singleton.h"
#include <qorelog/log-backend.h>
#include <qorelog/log-core.h>

#include <QJSEngine>
#include <QQmlEngine>
#include <QThread>
#include "log-callback-backend.h"
#include "log-logger.h"

using QoreLog::LogBackend;
using QoreLog::LogCore;

namespace {

// `logOrigin` of the object's engine, set by the host. An object without an engine has none.
QString qmlOriginOf(const QObject* obj)
{
    const QQmlEngine* e = qmlEngine(obj);
    return e ? e->property("logOrigin").toString() : QString();
}

// Comes from a call of a script, so it can throw there.
void throwTypeError(const QObject* obj, const QString& what)
{
    if (QJSEngine* e = qjsEngine(obj))
        e->throwError(QJSValue::TypeError, what);
    else
        qWarning("%s", qPrintable(what));
}

// Backends live on the main thread. One made by a worker would be used and deleted there
// while the worker's engine still knows it.
bool mayHaveBackends(const QObject* obj, const char* what)
{
    if (QThread::currentThread() == LogCore::instance()->thread())
        return true;
    throwTypeError(obj, QStringLiteral("Log.%1: only in the main script, not in a worker")
                            .arg(QLatin1String(what)));
    return false;
}

} // namespace

LogSingleton::LogSingleton(QObject* parent) : QObject(parent)
{
    LogCore::installOnce();
    LogCore::setOriginResolver(&qmlOriginOf);
    LogCore::setMisuseReporter(&throwTypeError);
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

QVariantList LogSingleton::history(qint64 from)
{
    return LogCore::instance()->history(from);
}

QObject* LogSingleton::fileBackend(const QString& path)
{
    return LogCore::instance()->fileBackend(path);
}

QObject* LogSingleton::callbackBackend(const QJSValue& fn)
{
    if (!mayHaveBackends(this, "callbackBackend"))
        return nullptr;
    if (!fn.isCallable()) {
        throwTypeError(this, QStringLiteral("Log.callbackBackend: not a function"));
        return nullptr;
    }
    return new CallbackBackend(fn, qjsEngine(this));
}

void LogSingleton::inject(const QVariantMap& rec)
{
    LogCore::instance()->inject(QoreLog::logRecordFromMap(rec));
}

void LogSingleton::addBackend(QObject* backend)
{
    if (!mayHaveBackends(this, "addBackend"))
        return;
    auto* b = qobject_cast<LogBackend*>(backend);
    const QString problem = b ? b->problem() : QStringLiteral("not a backend");
    if (problem.isEmpty())
        LogCore::instance()->addBackend(b);
    else
        throwTypeError(this, QStringLiteral("Log.addBackend: ") + problem);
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
