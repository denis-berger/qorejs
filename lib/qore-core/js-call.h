#pragma once

#include <QJSValue>
#include <QJSValueList>
#include <QString>

class QJSEngine;

// Running JavaScript from C++, with the one thing QJSValue::call() and
// QJSEngine::evaluate() do not tell: whether the result was returned or thrown.
// Both hand back a single QJSValue, so `isError()` misses `throw "text"` and
// takes an Error that was merely returned for a thrown one.
struct JsOutcome {
    QJSValue value;            // what it returned, or what it threw
    bool     threw = false;
    QString  trace;            // where it threw, "function@file:line" per line

    // What to print after "Uncaught ": "TypeError: message\n<stack>".
    QString describe() const;
    // The same without the stack.
    QString summary() const { return value.toString(); }
};

JsOutcome evaluateJs(QJSEngine& engine, const QString& source,
                     const QString& fileName = {}, int lineNumber = 1);

// importModule() swallows what a module throws while it runs, and returns the
// half-filled namespace.
JsOutcome importJs(QJSEngine& engine, const QString& fileName);

// Calls JS functions of one engine. Keep one per object that calls back: the
// try/catch it goes through is compiled on first use.
class JsCaller {
public:
    explicit JsCaller(QJSEngine& engine) : m_engine(engine) {}
    JsOutcome operator()(const QJSValue& fn, const QJSValueList& args = {});

private:
    QJSEngine& m_engine;
    QJSValue   m_guard;
};
