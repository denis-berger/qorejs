#include "log-callback-backend.h"

#include <QJSEngine>

#include <cstdio>

void CallbackBackend::emitRecord(const QoreLog::LogRecord& r)
{
    if (m_inCallback || !m_engine || !m_fn || !m_fn->isCallable())
        return;

    // A plain function call from C++ is fine outside evaluate() — only Promise
    // reaction registration is not (quirk #33). An exception thrown by the
    // callback comes back as an error VALUE here rather than propagating; report
    // it through the OTHER sinks (the ring/stderr) — writing it with qWarning
    // would land back in this callback on the next flush.
    m_inCallback = true;
    const QJSValue res = m_fn->call({ m_engine->toScriptValue(QoreLog::logRecordToMap(r)) });
    m_inCallback = false;

    if (res.isError())
        fprintf(stderr, "log: callback backend threw: %s\n",
                qPrintable(res.toString()));
}
