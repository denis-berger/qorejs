#include "log-callback-backend.h"

#include <QJSEngine>

#include <cstdio>

void CallbackBackend::emitRecord(const QoreLog::LogRecord& r)
{
    if (m_inCallback || !m_engine || !m_fn || !m_fn->isCallable())
        return;

    m_inCallback = true;
    const QJSValue res = m_fn->call({ m_engine->toScriptValue(QoreLog::logRecordToMap(r)) });
    m_inCallback = false;

    if (res.isError())
        fprintf(stderr, "log: callback backend threw: %s\n",
                qPrintable(res.toString()));
}
