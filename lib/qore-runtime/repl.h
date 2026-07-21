#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>

class QQmlEngine;

// Shared REPL evaluation core. A QObject so the same instance serves both the
// CLI cooked-mode front-end (direct method call) and a future Tui-based
// front-end (exposed to QML via `engine.newQObject(this)` + the Q_INVOKABLE
// evaluate()). It holds only the engine reference; engine lifetime — and the
// EventTracker's disableAutoQuit() — keep the loop alive across evals.
//
// evaluate() returns a single display string (result, formatted error, or empty
// for "nothing to print"); it knows nothing about how the line was read or how
// the text is rendered, so any input/output layer can drive it.
class Repl : public QObject {
    Q_OBJECT
public:
    explicit Repl(QQmlEngine& engine, QObject* parent = nullptr);

    // Evaluate one source snippet (a line, or a brace-balanced multi-line
    // buffer) and return a display string:
    //   - error      → "Uncaught <name>: <message>\n<stack>"
    //   - undefined  → "" (statements stay quiet; expressions print their value)
    //   - thenable   → "Promise { <pending> }" and a .then that prints the
    //                  resolved value (V4 has no async/await, quirk #2)
    //   - otherwise  → value.toString()
    Q_INVOKABLE QString evaluate(const QString& src);

    // Like evaluate(), but also captures any `console.log`/`print`/`qWarning`
    // emitted SYNCHRONOUSLY during the eval and returns it as `log` alongside
    // the `result`. Lets a remote front-end (telnet/Tui) echo a connection's
    // own console output back over its transport instead of the host stdout.
    // Output from LATER async settlement (Promise/timer callbacks that fire
    // after the line returns) can't be attributed and still hits host stdout.
    // Returns a JS object { result: "<display string>", log: "<captured text>" }.
    Q_INVOKABLE QJSValue evaluateLogged(const QString& src);

    // True if `src` is a complete, evaluable snippet — i.e. all braces/parens/
    // brackets are balanced and no string/block-comment is left open. V4 exposes
    // no incomplete-parse signal, so this cheap delimiter scan is how a front-end
    // decides whether to evaluate or keep reading a multi-line block under a
    // continuation prompt. Shared by the cooked-mode and Tui front-ends.
    Q_INVOKABLE bool isComplete(const QString& src) const;

    // Tab completion at `cursor` in `text`. Returns a JS object:
    //   { start, prefix, common, candidates }
    //   start       — index in `text` where the completed token begins
    //   prefix      — text[start:cursor], the partial identifier typed
    //   common      — longest prefix shared by all candidates (>= prefix)
    //   candidates  — sorted unique names beginning with `prefix`
    // Completion targets the global object, or — when a dotted-identifier base
    // precedes the cursor (e.g. "JSON.pa|") — the evaluated base object's own
    // members. Arbitrary base expressions are not evaluated (only a chain of
    // identifiers separated by dots), and no candidates are returned for an
    // empty prefix against the global object (would list ~everything). Pure
    // query: no side effects on the engine's global state.
    Q_INVOKABLE QJSValue complete(const QString& text, int cursor);

    // Signature help at `cursor` in `text`, for when the cursor sits inside a
    // call's argument list (e.g. "f.open(|" or "f.open(a,|"). Returns a JS
    // object:
    //   { callee, signatures }
    //   callee      — the last identifier of the called name (e.g. "open")
    //   signatures  — sorted unique "type name(args)" strings for every
    //                 matching public method (e.g. "bool open(int)")
    // Locates the enclosing call by scanning back for the nearest unmatched '('
    // (paren-depth), parses the dotted-identifier callee right before it, and —
    // only for a Qt-wrapped base (instance or class) — walks its QMetaObject.
    // A bare global callee that is itself a wrapped class is a constructor call
    // ("new QFile(|"), so `signatures` lists its public constructors instead
    // (e.g. "QFile()", "QFile(QString)"), rebranded with the typed name. Plain
    // JS functions have no typed signature in V4, so `signatures` is empty for
    // them (and whenever the cursor isn't inside a call). moc drops parameter
    // names, so signatures show types only ("open(int)"). Pure query.
    Q_INVOKABLE QJSValue signature(const QString& text, int cursor);

    // Reflect a Qt-wrapped value's readable Q_PROPERTYs into the schema-
    // declaration object form lib/cli.js's normalizeSchema consumes, keyed by
    // property name:
    //   { "interval": {type:"int", readOnly:false},
    //     "timerType": {type:"enum", values:["PreciseTimer",...], readOnly:false},
    //     "remainingTime": {type:"int", readOnly:true}, ... }
    // Recovers the QMetaObject exactly as complete() does (instance via
    // isQObject/toQObject, class via isQMetaObject/toQMetaObject), then walks
    // propertyCount() including inherited readable props (the embedder curates a
    // subset by declaring `schema` on the node — "node wins"). Type map: enum
    // (values from QMetaEnum) / bool / int-family / float / string; readOnly =
    // !isWritable(). Non-Qt value → empty object. Used by cli.qobject to derive
    // a live QObject node's schema for free (plan synergy #1). Pure query.
    Q_INVOKABLE QJSValue schemaOf(const QJSValue& obj);

private:
    QQmlEngine& m_engine;
};
