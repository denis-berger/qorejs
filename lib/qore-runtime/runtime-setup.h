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

// Convenience for the single-engine-per-process CLI: builds the QQmlEngine, a
// fresh tracker parented to it, and wires everything. Everything lives on the
// engine (which the caller owns).
Runtime makeRuntime(const QString& scriptPath,
                    const QStringList& scriptArgs);
