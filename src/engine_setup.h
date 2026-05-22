#pragma once

#include <QString>
#include <QStringList>

class QQmlEngine;
class EventTracker;
class RequireHost;
class ModuleLoader;

struct Runtime {
    QQmlEngine*   engine   = nullptr;
    EventTracker* tracker  = nullptr;
    RequireHost*  require  = nullptr;
    ModuleLoader* esm      = nullptr;
};

// Builds the QQmlEngine, installs exit/argv/timers/promise/require globals,
// and returns the wired-up runtime. Caller owns nothing; everything lives
// on the engine (which the caller owns).
Runtime makeRuntime(const QString& scriptPath,
                    const QStringList& scriptArgs);
