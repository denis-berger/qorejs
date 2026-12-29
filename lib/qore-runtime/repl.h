#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>

class QQmlEngine;

// The evaluation behind the REPL, the same for every front-end: the line reader (C++), the Tui one and
// remote ones (the global `repl`). It knows nothing of input and output. Whoever uses it keeps the
// event loop alive (EventTracker::disableAutoQuit()).
class Repl : public QObject {
    Q_OBJECT
public:
    explicit Repl(QQmlEngine& engine, QObject* parent = nullptr);

    // Runs a line or a block. What to show for it:
    //   thrown     "Uncaught <name>: <message>"
    //   undefined  "", so that statements stay quiet
    //   thenable   "Promise { <pending> }"; what it comes to is printed when it settles
    //   else       value.toString()
    Q_INVOKABLE QString evaluate(const QString& src);

    // The same as { result, log }: `log` has what was printed while it ran. What a timer or a promise
    // prints later goes to the stdout of the host.
    Q_INVOKABLE QJSValue evaluateLogged(const QString& src);

    // False while a bracket, a string or a block comment is open: then a front-end reads on. V4 does
    // not tell that a source is incomplete.
    Q_INVOKABLE bool isComplete(const QString& src) const;

    // What could be typed at `cursor`: { start, prefix, common, candidates }
    //   start       where in `text` the identifier begins
    //   prefix      what of it is typed
    //   common      the longest beginning that all candidates share (>= prefix)
    //   candidates  sorted, each once
    // Members of what is before a dot ("JSON.pa|"), else globals. That base is evaluated, so it has to
    // be a chain of identifiers. An empty prefix without a base gives nothing: it would be everything.
    Q_INVOKABLE QJSValue complete(const QString& text, int cursor);

    // For a cursor inside the parentheses of a call ("f.open(a,|"): { callee, signatures }
    //   callee      the last identifier, "open"
    //   signatures  "bool open(int)" for each public method of that name, sorted, each once. For a
    //               wrapped class ("new QFile(|") its constructors: "QFile(QString)".
    // Without the names of the parameters, which moc drops. Only Qt objects and classes have
    // signatures: for a function in JS, or outside of a call, there are none.
    Q_INVOKABLE QJSValue signature(const QString& text, int cursor);

    // The readable properties of a Qt object or class, inherited ones too, in the form in which
    // lib/cli.js declares a schema:
    //   { "interval":  {type:"int", readOnly:false, notify:"intervalChanged"},
    //     "timerType": {type:"enum", values:["PreciseTimer",...], numbers:[0,...], readOnly:false}, ... }
    // `numbers` has the values of the enum keys: JS reads such a property as a number. `notify` is
    // absent without a NOTIFY signal. {} for any other value. cli.qobject is built on it.
    Q_INVOKABLE QJSValue schemaOf(const QJSValue& obj);

    // The whole interface of a Qt object, from which a remote client makes a proxy for it
    // (plans/009-tui-remote.md §7):
    //   { typeName,
    //     properties: [ {name, type, writable, constant, notify?,
    //                    enumType?, values?, numbers?} ],
    //     signals:    [ {name, signature, args:[{name,type}]} ],
    //     methods:    [ {name, returnType, signature, args:[{name,type}]} ],
    //     enums:      [ {name, scoped, flag, values, numbers} ] }
    // Arrays in the order of declaration, so that the JSON is always the same and can be hashed.
    //
    // - Types are those of the metaobject ("QString", "double", "QVariant"), not those of schemaOf().
    //   Functions and signals declared in QML have QVariant throughout.
    // - `signals` has no NOTIFY signals. The property implies them, a proxy would declare them twice.
    // - The name of a parameter is "" for a method from C++.
    // - Only what the type itself declares: for a QML document its own members, without those of
    //   QObject. With `includeInherited` all of it, which a wrapper in C++ needs.
    // Any other value gives typeName "" and empty arrays.
    Q_INVOKABLE QJSValue interfaceOf(const QJSValue& obj, bool includeInherited = false);

private:
    QQmlEngine& m_engine;
};
