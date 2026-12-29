#pragma once

#include <QString>
#include <QStringList>

class QQmlEngine;
class EventTracker;
class RequireHost;
class ModuleLoader;

// What wiring an engine makes. The caller owns the engine, the helpers are its children.
struct Runtime {
    QQmlEngine*   engine   = nullptr;
    EventTracker* tracker  = nullptr;
    RequireHost*  require  = nullptr;
    ModuleLoader* esm      = nullptr;
};

// For hosts that embed qorejs. The defaults are those of the program.
struct RuntimeOptions {
    QString     scriptPath;                  // sets argv[0]/__filename/__dirname; empty → skip
    QStringList scriptArgs;
    bool        installExitGlobal   = true;  // false for embeds: scripts must not kill the host loop
    bool        installPosixSignals = true;  // false to leave the host's signal handlers alone
    int         maxSessions         = 16;    // live `Session` engines allowed on this thread
                                             // (env QOREJS_MAX_SESSIONS overrides)
};

// Puts all globals and the Qt bindings on an existing engine. There is one tracker per THREAD: the
// engines of a thread all get the same one (quirk #22). The caller owns it and decides what its
// auto-quit does (setQuitFn(), disableAutoQuit()).
Runtime installRuntimeOn(QQmlEngine& engine, EventTracker& tracker,
                         const RuntimeOptions& opts = {});

// The QML singletons as bare globals of `engine`: Sys, Fs, Crypto, Bytes, Mime and Log.
// They are found on the import path: addHostImportPaths() comes first.
void aliasSingletons(QQmlEngine& engine);

// A Runtime that owns its engine and tracker. Must be destroyed BEFORE the
// QCoreApplication: an engine that outlives it takes the process down when one
// of its threads (an XMLHttpRequest in flight, a Worker) next runs an event.
// The tracker goes last, because what the engine still holds releases it.
struct OwnedRuntime : Runtime {
    explicit OwnedRuntime(const Runtime& rt) : Runtime(rt) {}
    ~OwnedRuntime();
    OwnedRuntime(const OwnedRuntime&) = delete;
    OwnedRuntime& operator=(const OwnedRuntime&) = delete;
};

// The same with a new engine and a new tracker, for a program with one engine.
OwnedRuntime makeRuntime(const QString& scriptPath,
                         const QStringList& scriptArgs);
