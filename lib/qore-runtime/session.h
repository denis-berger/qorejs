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

// An engine of its own on the thread of its host: own globals, own require cache, own singletons. So
// the connections of one server do not share state. For scripts: docs/qorejs/07-async.md.
//
// It shares the tracker of its host, since there is one per thread (quirk #22), and retains it while it
// lives (quirk #31).
//
// HARD RULE: a QJSValue belongs to its engine, so none may cross, in either direction. Values are
// copied, all the way down. What has no copy does not cross, a function or an object (QObject) the
// session made: get() and invoke() then give undefined, set() and load() false, with an errorString.
// Two exceptions: the callback given to on() stays with the host engine and is called there, and a
// QObject of the HOST may go in (a socket as `ttyDevice`) and come out again. One made with `new` is
// not garbage collected any more after that: see JsSession::lend().
//
// The host has to hold every session, or the garbage collector ends it some time.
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

    // The name of this session in the log, by which a host tells its peers apart
    // (plans/009-tui-remote.md §6.4). The Log plugin reads it from a dynamic property of the engine,
    // since this layer must not link it. Set it before load(), or the document starts without it. ""
    // for none.
    QString origin() const { return m_origin; }
    void    setOrigin(const QString& o);

    // --- document half -------------------------------------------------------
    // `props` are initial properties: a Screen needs its `ttyDevice` before componentComplete().
    Q_INVOKABLE bool load(const QString& urlOrPath, const QVariantMap& props);
    Q_INVOKABLE bool load(const QString& urlOrPath) { return load(urlOrPath, {}); }

    // Only compiles the document: with that a server checks it at startup, without the terminal being
    // taken. False + errorString if it does not compile.
    Q_INVOKABLE bool compile(const QString& urlOrPath);

    // Whether the root object of a document has this property, so what kind of document
    // it is. Its objects are made for that and deleted again, but it does not run: no
    // binding, no Component.onCompleted. False + errorString if it does not compile.
    Q_INVOKABLE bool rootHas(const QString& urlOrPath, const QString& property);

    // --- code half (REPL front-ends) ----------------------------------------
    // Those of the session's own Repl, with a QVariant for a QJSValue.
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
    // Calls `callback` in the host engine. False if the root has no such signal.
    Q_INVOKABLE bool     on(const QString& signalName, const QJSValue& callback);

    // For a module the host has generated. Before load(): types are resolved when the document is
    // compiled. False if there is no engine.
    Q_INVOKABLE bool     addImportPath(const QString& dir);

    // Gives the session engine a global variable: a copy of `value`, or a QObject of
    // the host (the HARD RULE above). For what the whole document has to reach, its
    // singletons too, which see no property of the root. false + errorString for a
    // value that cannot cross.
    Q_INVOKABLE bool     setGlobal(const QString& name, const QVariant& value);

    // No destroy() here: the one that every object has in QML deletes it from the event loop. So it
    // may be called twice, and inside an on() callback.

signals:
    // The session called Qt.quit() or Qt.exit(code). That ends neither the host nor the
    // session: what it means is up to the host, which may destroy() the session here. With
    // nobody listening there is a warning.
    void quitRequested(int code);

public:
    // Set by installRuntimeOn: the tracker of this thread, and how many sessions may live.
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
