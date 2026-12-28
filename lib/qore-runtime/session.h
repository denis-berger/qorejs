#pragma once

#include <QJSValue>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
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
//   s.setGlobal("db", { path: "/x" });             // before load()
//   s.get("title"); s.set("title", "x"); s.invoke("refresh", [1, 2]);
//   s.quitRequested.connect(function (code) { … }); // it called Qt.quit() or Qt.exit(code)
//   s.destroy();
//
// HARD RULE: a QJSValue is engine-bound, so none may cross this seam, in either
// direction. Every accessor copies: objects and arrays arrive as new objects and
// arrays of the other engine, all the way down. What cannot be copied does not
// cross: a function, and an object (QObject) the session made — get() and
// invoke() then give undefined, set() and load() false, with an errorString.
// Two exceptions: the callback handed to on() stays with the host engine and is
// called there, and a QObject of the HOST may go in (the QTcpSocket passed to
// load() as `ttyDevice`) and come out again. The session only points at it. One
// made with `new` is not garbage collected any more after that: it lives until
// its deleteLater(), or as long as the host engine.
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
    // Where require("./x") of the document looks. load() sets it to the document's own
    // folder; a host whose document comes from elsewhere (qrc) sets it before.
    Q_PROPERTY(QString rootDir     READ rootDir WRITE setRootDir)

public:
    Q_INVOKABLE JsSession();
    ~JsSession() override;

    bool    isValid() const     { return m_engine != nullptr; }
    bool    isLoaded() const    { return m_root != nullptr; }
    QString errorString() const { return m_error; }
    QString rootDir() const;
    void    setRootDir(const QString& dir);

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

    // Whether the root object of a document has this property, so what kind of document
    // it is. Its objects are made for that and deleted again, but it does not run: no
    // binding, no Component.onCompleted. False + errorString if it does not compile.
    Q_INVOKABLE bool rootHas(const QString& urlOrPath, const QString& property);

    // --- code half (REPL front-ends) ----------------------------------------
    // Forwarders onto the session engine's own Repl core, converted to QVariant.
    Q_INVOKABLE QString  evaluate(const QString& src);
    Q_INVOKABLE QVariant evaluateLogged(const QString& src);
    Q_INVOKABLE bool     isComplete(const QString& src);
    Q_INVOKABLE QVariant complete(const QString& text, int cursor);
    Q_INVOKABLE QVariant signature(const QString& text, int cursor);

    // --- root-object access (copies, see the HARD RULE above) ---------------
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

    // Gives the session engine a global variable: a copy of `value`, or a QObject of
    // the host (the HARD RULE above). For what the whole document has to reach, its
    // singletons too, which see no property of the root. false + errorString for a
    // value that cannot cross.
    Q_INVOKABLE bool     setGlobal(const QString& name, const QVariant& value);

    // There is no destroy() here: in JS `session.destroy()` is the one QML gives
    // every object, which deletes it from the event loop. It may therefore be
    // called twice, and inside an on() callback. ~JsSession does the rest.

signals:
    // The session called Qt.quit() or Qt.exit(code). That ends neither the host nor the
    // session: what it means is up to the host, which may destroy() the session here. With
    // nobody listening there is a warning.
    void quitRequested(int code);

public:
    // Set once per thread by installRuntimeOn: the host tracker every session on
    // this thread shares, and the live-engine cap.
    static thread_local EventTracker* s_tracker;
    static thread_local int           s_live;
    static thread_local int           s_max;

private:
    void closeDocument();
    void lend(QObject* o);
    QVariant inbound(const QVariant& v, bool* lost);
    QVariant outbound(const QVariant& v, bool* lost);

    QQmlEngine*     m_engine    = nullptr;
    QQmlComponent*  m_component = nullptr;
    QPointer<QObject> m_root;      // it may be deleted from inside (deleteLater())
    Repl*           m_repl      = nullptr;
    Runtime         m_runtime;
    QList<QObject*> m_relays;      // SignalRelay children (session.cpp-local type)
    QString         m_error;
    QString         m_origin;
    QVariant        m_prevScope;   // ambient log origin, saved across a ttyDevice read
    QList<QMetaObject::Connection> m_scopeConnections;   // ... made by load()
    QList<QPointer<QObject>>       m_lent;   // host objects the session points at
};
