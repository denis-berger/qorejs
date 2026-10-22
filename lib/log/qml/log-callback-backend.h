#pragma once

#include <QJSEngine>   // QPointer<QJSEngine> needs the complete type
#include <QJSValue>
#include <QPointer>

#include <qorelog/log-backend.h>

// Hands each record to a JS function as the history() map. Deferred, because
// JS must run on the main thread.
//
// Records logged from inside the callback are dropped by this backend only:
// otherwise a callback that logs would schedule another flush, forever.
//
// Lifetime: LogCore owns the backend, so it can outlive the engine, and
// ~QJSValue after ~QJSEngine is a use-after-free. When the engine dies first
// the function is held by pointer and deliberately leaked.
class CallbackBackend : public QoreLog::LogBackend {
    Q_OBJECT

public:
    // QJSValue has no public engine(), so the caller passes the one to convert with.
    CallbackBackend(const QJSValue& fn, QJSEngine* eng, QObject* parent = nullptr)
        : QoreLog::LogBackend(parent), m_fn(new QJSValue(fn)), m_engine(eng)
    {
        // Drop without deleting: V4 is already gone here.
        if (eng)
            connect(eng, &QObject::destroyed, this, [this] { m_fn = nullptr; });
    }

    ~CallbackBackend() override { delete m_fn; }

    bool deferred() const override { return true; }

    void emitRecord(const QoreLog::LogRecord& r) override;

private:
    QJSValue* m_fn = nullptr;
    QPointer<QJSEngine> m_engine;
    bool m_inCallback = false;
};
