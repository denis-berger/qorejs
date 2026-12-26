#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>

#include <memory>
#include <optional>

#include "js-call.h"

class EventTracker;
class QDeadlineTimer;
class QThread;

// Worker — runs a script in a separate thread with its own QQmlEngine.
// Communication via postMessage/onmessage with JSON serialization.
//
// Main-thread JS API:
//   var w = new Worker("worker.js");
//   w.onmessage = function(args) { var data = args[0]; ... };
//   w.onerror = function(args) { var what = args[0]; ... };    // { message, stack }
//   w.postMessage({ key: "value" });
//   w.terminate();
//
// Worker script API:
//   onmessage = function(args) { var data = args[0]; ... };
//   postMessage({ result: 42 });
//
// A worker is an async operation of its creator: it retains the creator's
// tracker and is pinned against the GC until its thread has finished — by
// itself (no onmessage handler and nothing pending) or through terminate().

class JsWorker : public QObject {
    Q_OBJECT

    Q_PROPERTY(QJSValue onmessage READ onmessage WRITE setOnmessage)
    // Gets what the worker did not catch. Without it that goes to stderr.
    Q_PROPERTY(QJSValue onerror READ onerror WRITE setOnerror)

public:
    Q_INVOKABLE explicit JsWorker(const QString& scriptPath);
    ~JsWorker() override;

    Q_INVOKABLE void postMessage(const QJSValue& data);
    Q_INVOKABLE void terminate();

    QJSValue onmessage() const;
    void setOnmessage(const QJSValue& fn);
    QJSValue onerror() const { return m_onerror; }
    void setOnerror(const QJSValue& fn) { m_onerror = fn; }

    // The tracker of the engine(s) on this thread, retained while a worker
    // runs. Set by installRuntimeOn, and by a worker for its own thread.
    static thread_local EventTracker* s_tracker;

    // Stop every worker `engine` created and wait for the threads. Whoever
    // deletes an engine calls this first: a running worker is pinned, so the
    // engine does not delete it, and its thread must not outlive the
    // application. Threads stuck in a native call are given up after 2 s in all.
    static void stopAll(QJSEngine* engine);

    // Threads given up that still run. The process must then leave through
    // _exit(): static destruction would pull Qt out from under them.
    static int abandonedThreads();

    // What the two threads share. Held by both, so a thread that outlives its
    // JsWorker (stuck in a native call) never touches a dead object.
    struct Link;

private:
    void deliverToMain(const QString& json);
    void takeErrors(bool print = false);
    void releaseTrackerOnce();
    void onThreadFinished();
    void join(const QDeadlineTimer& deadline);
    JsCaller& call(QJSEngine& engine);

    std::shared_ptr<Link> m_link;
    QJSValue              m_onmessage;
    QJSValue              m_onerror;
    std::optional<JsCaller> m_call;   // made on first use
    QThread*              m_thread          = nullptr;
    bool                  m_retainedTracker = false;
};
