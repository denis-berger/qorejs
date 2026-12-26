#pragma once

#include <QString>
#include <QStringList>

class QQmlEngine;
class EventTracker;
class RequireHost;
class ModuleLoader;

// Per-engine handles produced by wiring a runtime. The caller owns the engine;
// the require/esm helpers are parented to it.
struct Runtime {
    QQmlEngine*   engine   = nullptr;
    EventTracker* tracker  = nullptr;
    RequireHost*  require  = nullptr;
    ModuleLoader* esm      = nullptr;
};

// Knobs for embedding hosts. Defaults match the qorejs CLI.
struct RuntimeOptions {
    QString     scriptPath;                  // sets argv[0]/__filename/__dirname; empty → skip
    QStringList scriptArgs;
    bool        installExitGlobal   = true;  // false for embeds: scripts must not kill the host loop
    bool        installPosixSignals = true;  // false to leave the host's signal handlers alone
    int         maxSessions         = 16;    // live `Session` engines allowed on this thread
                                             // (env QOREJS_MAX_SESSIONS overrides)
};

// Wire all qorejs globals + Qt bindings onto an EXISTING engine against an
// EXISTING tracker. The tracker is a per-thread resource: to run several
// engines on one thread, construct ONE EventTracker and call this once per
// engine with the SAME tracker (the thread_local binding writes are then
// idempotent). The caller owns the tracker and its auto-quit policy
// (EventTracker::setQuitFn / disableAutoQuit).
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

// Convenience for the single-engine-per-process CLI: builds the QQmlEngine and
// a fresh tracker and wires everything.
OwnedRuntime makeRuntime(const QString& scriptPath,
                         const QStringList& scriptArgs);
