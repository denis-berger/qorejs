#pragma once

#include <QJSEngine>   // QPointer<QJSEngine> needs the complete type
#include <QJSValue>
#include <QPointer>

#include <qorelog/log-backend.h>

// Calls a JS function with each record, as the map history() has. On the main thread, hence deferred.
//
// LogCore owns it, so it can outlive the engine, and a QJSValue must not be deleted after its engine:
// the function is leaked then.
// the function is held by pointer and deliberately leaked.
class CallbackBackend : public QoreLog::LogBackend {
    Q_OBJECT

public:
    // `eng` converts the records. A QJSValue does not tell its engine.
    CallbackBackend(const QJSValue& fn, QJSEngine* eng, QObject* parent = nullptr)
        : QoreLog::LogBackend(parent), m_fn(new QJSValue(fn)), m_engine(eng)
    {
        // Not deleted: V4 is gone already.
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
