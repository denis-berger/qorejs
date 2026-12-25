#pragma once

#include <QJSValue>
#include <QObject>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include "runtime-setup.h"

class QQmlComponent;
class QQmlEngine;
class EventTracker;
class Repl;

// Session — an isolated QQmlEngine on the SAME thread and the SAME EventTracker
// as its host (plans/011-tui-terminal-abstraction.md §7.3). What Worker is to
// threads, Session is to engines: one global object, one require cache, one set
// of singletons per session, so N connections to one server process no longer
// share (and clobber) each other's state.
//
// The tracker is deliberately shared, not per-session: it is a per-THREAD
// resource (quirk #22) — binding two trackers on one thread silently
// mis-accounts async ops. A live session retains it (long-lived actor, quirk
// #31) so a host with auto-quit enabled cannot idle-quit out from under it.
//
// JS API:
//   var s = new Session();
//   if (!s.valid) print(s.errorString);            // session cap reached
//   s.load("/opt/app/ui.qml", { ttyDevice: sock }); // false + errorString
//   s.on("done", function () { ... });
//   s.evaluate("1+1");                              // "2" (display string)
//   var r = s.evaluateLogged(line);                 // { result, log }
//   s.get("title"); s.set("title", "x"); s.invoke("refresh", [1, 2]);
//   s.destroy();
//
// HARD RULE: a QJSValue is engine-bound, so none may cross this seam outbound.
// Every accessor converts through QVariant (the host engine re-wraps natively).
// Inbound is fine — a host-engine callback handed to on() is called on the host
// engine. The one deliberate cross-engine pointer is a QObject* passed in
// load()'s initial properties (e.g. the host's QTcpSocket as `ttyDevice`): a
// plain QIODevice the session only points at, never owns.
//
// Sessions have JavaScriptOwnership (constructed with `new Session()` in JS), so
// a host MUST keep a reference to every live session — dropping the last one
// hands it to the GC at an unpredictable time.
class JsSession : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool    valid       READ isValid       CONSTANT)
    Q_PROPERTY(QString errorString READ errorString)
    Q_PROPERTY(bool    loaded      READ isLoaded)
    Q_PROPERTY(QString origin      READ origin WRITE setOrigin)

public:
    Q_INVOKABLE JsSession();
    ~JsSession() override;

    bool    isValid() const     { return m_engine != nullptr; }
    bool    isLoaded() const    { return m_root != nullptr; }
    QString errorString() const { return m_error; }

    // A name for this session in the log dispatch plane. A host running one
    // engine per client sets it so a per-peer log backend can keep the tenants
    // apart (plans/009-tui-remote.md §6.4). It is published as a dynamic property on
    // the session's QQmlEngine, which is how the Log plugin reads it WITHOUT
    // this layer linking or symbol-referencing LogCore (the plugin is dlopen'd
    // and host-portable; qore-runtime must not depend on it). Set it BEFORE
    // load() to attribute the document's construction. Empty = untracked, the
    // default.
    QString origin() const { return m_origin; }
    void    setOrigin(const QString& o);

    // --- document half -------------------------------------------------------
    // `props` are applied as INITIAL properties (createWithInitialProperties),
    // so a Screen sees `ttyDevice` BEFORE componentComplete — a post-hoc set()
    // would be too late (tui-screen-base.cpp swaps the tty in initTerminal).
    Q_INVOKABLE bool load(const QString& urlOrPath, const QVariantMap& props);
    Q_INVOKABLE bool load(const QString& urlOrPath) { return load(urlOrPath, {}); }

    // Compile a document without instantiating it — the fail-fast check a
    // server wants at startup (instantiating would seize a terminal or warn
    // about a non-tty stdout). false + errorString on a compile error.
    Q_INVOKABLE bool compile(const QString& urlOrPath);

    // --- code half (REPL front-ends) ----------------------------------------
    // Forwarders onto the session engine's own Repl core, converted to QVariant.
    Q_INVOKABLE QString  evaluate(const QString& src);
    Q_INVOKABLE QVariant evaluateLogged(const QString& src);
    Q_INVOKABLE bool     isComplete(const QString& src);
    Q_INVOKABLE QVariant complete(const QString& text, int cursor);
    Q_INVOKABLE QVariant signature(const QString& text, int cursor);

    // --- root-object access (engine-safe: no QJSValue, no QObject*) ---------
    Q_INVOKABLE QVariant get(const QString& prop);
    Q_INVOKABLE bool     set(const QString& prop, const QVariant& value);
    Q_INVOKABLE QVariant invoke(const QString& method, const QVariantList& args);
    Q_INVOKABLE QVariant invoke(const QString& method) { return invoke(method, {}); }
    // Connect a host-engine callback to a signal on the loaded root. False if
    // there is no such signal (a host can use that to pick a fallback).
    Q_INVOKABLE bool     on(const QString& signalName, const QJSValue& callback);

    // Extend the session engine's QML import path — the runtime twin of the
    // host-side addImportPath() global: a host that generates a module at
    // runtime (the local `Device` back under --serve-web --device) must point
    // each session's OWN engine at it before load(). No-op (false) once the
    // engine is gone. Must run before load(): types resolve at compile time.
    Q_INVOKABLE bool     addImportPath(const QString& dir);

    // Tear down: relays first, then (deferred to the top of the event loop)
    // root, component and engine. Idempotent — `done` and `closed` may both
    // fire. Deferral is load-bearing: destroy() is normally called from INSIDE
    // a relay callback, i.e. inside a signal emission from an object owned by
    // the engine being deleted.
    Q_INVOKABLE void destroy();

    // Set once per thread by installRuntimeOn: the host tracker every session on
    // this thread shares, and the live-engine cap.
    static thread_local EventTracker* s_tracker;
    static thread_local int           s_live;
    static thread_local int           s_max;

signals:
    void ended();

private:
    void teardownNow();

    QQmlEngine*     m_engine    = nullptr;
    QQmlComponent*  m_component = nullptr;
    QObject*        m_root      = nullptr;
    Repl*           m_repl      = nullptr;
    Runtime         m_runtime;
    QList<QObject*> m_relays;      // SignalRelay children (session.cpp-local type)
    QString         m_error;
    QString         m_origin;
    QVariant        m_prevScope;   // ambient log origin, saved across a ttyDevice read
    bool            m_retained   = false;
    bool            m_destroying = false;
};
