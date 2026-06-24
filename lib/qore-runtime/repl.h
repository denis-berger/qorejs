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

private:
    QQmlEngine& m_engine;
};
