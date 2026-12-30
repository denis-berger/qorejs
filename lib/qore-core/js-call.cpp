#include "js-call.h"

#include <QJSEngine>
#include <QStringList>

// -----------------------------------------------------------------------------

QString JsOutcome::describe() const
{
    const QString stack = value.isError()
        ? value.property(QStringLiteral("stack")).toString() : trace;
    return stack.isEmpty() ? summary() : summary() + u'\n' + stack;
}

// -----------------------------------------------------------------------------

// evaluate() reports a frame as "function:line:column:file".
static QString formatTrace(const QStringList& frames)
{
    QStringList out;
    for (const QString& frame : frames) {
        const QString file = frame.section(u':', 3);
        out << QStringLiteral("%1@%2:%3").arg(frame.section(u':', 0, 0), file,
                                             frame.section(u':', 1, 1));
    }
    return out.join(u'\n');
}

// -----------------------------------------------------------------------------

JsOutcome evaluateJs(QJSEngine& engine, const QString& source,
                     const QString& fileName, int lineNumber)
{
    QStringList frames;
    JsOutcome out;
    out.value = engine.evaluate(source, fileName, lineNumber, &frames);
    out.trace = formatTrace(frames);
    // An Error made in C++ carries no stack, and then the throw has none either.
    out.threw = !frames.isEmpty() ||
                (out.value.isError() &&
                 out.value.property(QStringLiteral("stack")).toString().isEmpty());
    return out;
}

// -----------------------------------------------------------------------------

JsOutcome importJs(QJSEngine& engine, const QString& fileName)
{
    JsOutcome out;
    out.value = engine.importModule(fileName);
    // Since Qt 6.12 it returns what the module threw. The namespace is an object without a prototype.
    out.threw = !out.value.isObject() || !out.value.prototype().isNull();
    if (engine.hasError()) {              // with Qt 6.8: it threw while it ran
        out.value = engine.catchError();
        out.threw = true;
    }
    return out;
}

// -----------------------------------------------------------------------------

JsOutcome JsCaller::operator()(const QJSValue& fn, const QJSValueList& args)
{
    if (m_guard.isUndefined()) {
        m_guard = m_engine.evaluate(QStringLiteral(
            "(function(fn, args){"
            "  try { return [fn.apply(undefined, args)]; }"
            "  catch (e) { return [e, true]; }"
            "})"));
    }
    QJSValue list = m_engine.newArray(uint(args.size()));
    for (qsizetype i = 0; i < args.size(); ++i)
        list.setProperty(quint32(i), args.at(i));

    // No array: the guard itself was stopped (QJSEngine::setInterrupted()).
    const QJSValue result = m_guard.call({ fn, list });
    if (!result.isArray())
        return { result, true, {} };
    return { result.property(0), result.property(1).toBool(), {} };
}
