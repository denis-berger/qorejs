#pragma once

#include <QJSEngine>   // QPointer<QJSEngine> needs the complete type
#include <QJSValue>
#include <QPointer>

#include <qorelog/log-backend.h>

// CallbackBackend — a LogBackend that hands every accepted record to a JS
// callback as the history() map ({level,category,file,line,time,msg}). It is
// the script-facing sink: a backend for a transport the C++ side knows nothing
// about — the tui-remote device log channel ships records as frames on the
// session WebSocket (plans/tui-remote.md §6.4) with no new C++ per transport.
//
// deferred() == true: the callback runs JS, so it must run on the MAIN thread
// (a Worker's record would otherwise re-enter V4 from the worker thread), and
// LogCore's deferred flush is exactly that guarantee. A side effect worth
// knowing: records reach the callback one event-loop turn late, batched.
//
// Re-entrancy: a callback that itself logs (a failed socket write warns) would
// append a record, which schedules ANOTHER flush, which calls back, which
// warns… — a slow infinite loop rather than a stack overflow. m_inCallback
// drops records emitted from inside the callback so the cycle cannot start;
// the callback's own logging still reaches the ring, stderr and every other
// backend.
//
// Lifetime: a registered backend is owned by the process-global LogCore, so it
// OUTLIVES the engine whenever a host deletes its engine before exit (an
// embedder via installRuntimeOn; the qorejs CLI happens to leak its engine).
// A QJSValue holding a JS function is a managed V4 value in the engine's
// persistent-value storage, and ~QJSValue reaches into that storage — running
// it after the engine is gone is a use-after-free. The QPointer guards the
// CALL, not the destructor, and QObject::destroyed is too late to clear it
// (it's emitted from ~QObject, after ~QJSEngine already deleted the V4 engine).
// So the callback is held by POINTER and deliberately LEAKED when the engine
// dies first: dropping one QJSValue allocation once per dead engine is the
// cheap half of the trade.
//
// Created via Log.callbackBackend(fn); registered with Log.addBackend(b).
class CallbackBackend : public QoreLog::LogBackend {
    Q_OBJECT

public:
    // `eng` is the engine the record map is converted with. QJSValue carries no
    // back-pointer to its engine (no public QJSValue::engine()), so the factory
    // — LogSingleton, which HAS one via qjsEngine(this) — passes it in.
    CallbackBackend(const QJSValue& fn, QJSEngine* eng, QObject* parent = nullptr)
        : QoreLog::LogBackend(parent), m_fn(new QJSValue(fn)), m_engine(eng)
    {
        // Null the pointer WITHOUT deleting: by the time this fires the V4
        // engine is already down, so freeing the value is exactly what must not
        // happen. Also stops emitRecord dereferencing it.
        if (eng)
            connect(eng, &QObject::destroyed, this, [this] { m_fn = nullptr; });
    }

    ~CallbackBackend() override { delete m_fn; }   // no-op once the engine died

    bool deferred() const override { return true; }

    void emitRecord(const QoreLog::LogRecord& r) override;

private:
    QJSValue* m_fn = nullptr;       // leaked (set to nullptr) if the engine dies first
    QPointer<QJSEngine> m_engine;   // cleared if the engine dies first (backends outlive it)
    bool m_inCallback = false;
};
