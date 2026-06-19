#pragma once

#include <QJSValue>
#include <QMutex>
#include <QObject>
#include <QStringList>

#include <functional>

class QEventLoop;
class QQmlEngine;
class EventTracker;
class QThread;

// Workers are an async operation: while one is running, the host engine's
// event loop must stay alive so messages can come back. JsWorker retains
// the host tracker on construction and releases it on terminate() (or
// destruction).

// Worker — runs a script in a separate thread with its own QQmlEngine.
// Communication via postMessage/onmessage with JSON serialization.
//
// Main-thread JS API:
//   var w = new Worker("worker.js");
//   w.onmessage = function(args) { var data = args[0]; ... };
//   w.postMessage({ key: "value" });
//   w.terminate();
//
// Worker script API:
//   onmessage = function(args) { var data = args[0]; ... };
//   postMessage({ result: 42 });

class JsWorker : public QObject {
    Q_OBJECT

    Q_PROPERTY(QJSValue onmessage READ onmessage WRITE setOnmessage)

public:
    Q_INVOKABLE explicit JsWorker(const QString& scriptPath);
    ~JsWorker() override;

    Q_INVOKABLE void postMessage(const QJSValue& data);
    Q_INVOKABLE void terminate();

    QJSValue onmessage() const;
    void setOnmessage(const QJSValue& fn);

    // Called from worker thread to deliver a message to the main thread.
    // Queued via QMetaObject::invokeMethod — must be a Q_INVOKABLE.
    Q_INVOKABLE void deliverToMain(const QString& json);

    // Called from the worker thread once its engine + inbox are wired up,
    // and again with nullptrs just before the engine is torn down.
    void setWorkerHandles(QObject* inbox, QEventLoop* loop);

    // Set once by registerQtBindings — the host engine's tracker that this
    // Worker should retain while running.
    static thread_local EventTracker* s_tracker;

    // Injected by the host app at startup so a Worker thread can register the
    // same Qt bindings on its own engine. Keeps qore-core free of any
    // dependency on the qt-bindings layer (which depends back on qore-core).
    static std::function<void(QQmlEngine&, EventTracker&)> s_registrar;

private:
    void releaseTrackerOnce();
    bool m_retainedTracker = false;

    QString     m_scriptPath;
    QJSValue    m_onmessage;
    QThread*    m_thread     = nullptr;
    QObject*    m_inbox      = nullptr; // guarded by m_mutex
    QEventLoop* m_loop       = nullptr; // guarded by m_mutex
    QStringList m_pending;              // guarded by m_mutex; messages
                                        // posted before the worker engine
                                        // finished bootstrapping
    QMutex      m_mutex;
    bool        m_terminated = false;
};
