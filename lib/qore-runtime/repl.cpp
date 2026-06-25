#include "repl.h"

#include "hard-exit.h"

#include <QJSValue>
#include <QJSValueIterator>
#include <QList>
#include <QQmlEngine>
#include <QStringList>
#include <QtGlobal>

#include <algorithm>

// --- synchronous console capture -----------------------------------------
// `console.log()`/`print()` in QML route through Qt's process-global message
// handler (the one main.cpp installs to split stdout/stderr). To send a
// connection's own log output back over its transport, evaluateLogged() swaps
// a capture handler around the eval: while a thread_local sink is set, messages
// append to it instead of falling through to the host handler. The handler is
// installed once (on first use) and always defers to the host handler when no
// sink is set, so non-capturing output is unchanged.
//
// Single-threaded use (the telnet sample evaluates one connection at a time on
// the main thread); a future per-connection-thread console would keep the
// thread_local sink, since the handler reads it per calling thread.
namespace {
thread_local QString* tp_sink = nullptr;
bool g_installed = false;            // capture handler installed exactly once
QtMessageHandler g_prevHandler = nullptr;

void captureHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg)
{
    if (tp_sink) {
        tp_sink->append(msg);
        tp_sink->append(u'\n');
        return;
    }
    // Defer to the host handler — but only if it's a *different* handler. When a
    // host installs none (e.g. the console-server embed), qInstallMessageHandler
    // returns nullptr/the default; guarding here (plus the g_installed flag in
    // evaluateLogged) stops a second install from setting g_prevHandler =
    // captureHandler, which would recurse forever on the next non-captured msg.
    if (g_prevHandler && g_prevHandler != captureHandler)
        g_prevHandler(type, ctx, msg);
}
} // namespace

Repl::Repl(QQmlEngine& engine, QObject* parent)
    : QObject(parent), m_engine(engine) {}

QString Repl::evaluate(const QString& src)
{
    // Evaluate directly — do NOT route through runner's runJsEval, which calls
    // tracker.topLevelFinished() (the REPL keeps the loop alive via
    // disableAutoQuit instead).
    QJSValue r = m_engine.evaluate(src, QStringLiteral("<repl>"));

    if (r.isError()) {
        // A hard-exit sentinel (QCommandLineParser::process() in JS mode —
        // plans/hard-exit.md) is not a real error; render it cleanly instead
        // of dumping the raw sentinel message. The REPL session continues: a
        // hard exit can't unwind out of a single eval here.
        if (int code = qorejs::hardExitCode(r.property("message").toString()); code >= 0)
            return QStringLiteral("[process() requested exit(%1) — session continues]")
                .arg(code);
        // REPL errors print but do not set the exit code — the session
        // continues. We show name + message only: the V4 stack for an inline
        // eval is just a noisy, URL-encoded `%entry@file:%3Crepl%3E:1` line.
        return QStringLiteral("Uncaught %1: %2")
            .arg(r.property("name").toString(), r.property("message").toString());
    }

    // A thenable (Promise): the opaque object's toString() is useless, so print
    // a placeholder and attach resolve/reject handlers that surface the value
    // when the promise settles (no async/await — quirk #2). The loop stays
    // alive via disableAutoQuit, so the callback fires.
    //
    // We attach the .then via a separate engine.evaluate() (not a C++
    // QJSValue::call on r.property("then")) because V4 only registers a
    // *firing* reaction when .then is called from within a JS script: a
    // post-evaluate C++ call silently never fires (microtask drain is tied to
    // evaluate boundaries — quirk #4). Routing the promise through a temp
    // global mirrors the user's own inline `.then(...)`, which works.
    if (r.property("then").isCallable()) {
        // Route the promise through a temp global so .then runs INSIDE an
        // evaluate (a post-evaluate C++ .then call never fires — quirk #33).
        // Sloppy-mode `this` is the global object, so we can also delete the
        // temp afterward and leave the global clean.
        m_engine.globalObject().setProperty(QStringLiteral("__repl_p"), r);
        m_engine.evaluate(QStringLiteral(
            "(function(){"
            "  this.__repl_p.then("
            "    function(v){ console.log('=> ' + v); },"
            "    function(e){ console.log('! ' + "
            "      (e && e.message ? e.message : String(e))); });"
            "  delete this.__repl_p;"
            "}).call(null);"));
        return QStringLiteral("Promise { <pending> }");
    }

    // `var x = 1` / `;` evaluate to undefined — stay quiet (Node prints
    // "undefined", but that's noise for a sysadmin REPL).
    if (r.isUndefined())
        return {};

    return r.toString();
}

QJSValue Repl::evaluateLogged(const QString& src)
{
    // Install the capture handler once (it stashes the host's handler, e.g. the
    // one main.cpp installs); thereafter it routes by the thread_local sink.
    // Gate on a dedicated flag, NOT on g_prevHandler being non-null: a host with
    // no prior handler yields g_prevHandler == nullptr, and re-installing would
    // then capture our own handler as the "previous" one (infinite recursion).
    if (!g_installed) {
        g_prevHandler = qInstallMessageHandler(captureHandler);
        g_installed = true;
    }

    QString captured;
    tp_sink = &captured;
    const QString result = evaluate(src);   // reuse the formatting/Promise logic
    tp_sink = nullptr;                       // stop capturing; async logs hit host stdout

    QJSValue obj = m_engine.newObject();
    obj.setProperty(QStringLiteral("result"), result);
    obj.setProperty(QStringLiteral("log"), captured);
    return obj;
}

bool Repl::isComplete(const QString& s) const
{
    int depth = 0;
    enum { Code, LineComment, BlockComment, String } state = Code;
    QChar quote;
    bool escape = false;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        const QChar n = (i + 1 < s.size()) ? s.at(i + 1) : QChar();
        switch (state) {
        case String:
            if (escape)            escape = false;
            else if (c == u'\\')   escape = true;
            else if (c == quote)   state = Code;
            break;
        case LineComment:
            if (c == u'\n')        state = Code;
            break;
        case BlockComment:
            if (c == u'*' && n == u'/') { state = Code; ++i; }
            break;
        default: // Code
            if (c == u'\'' || c == u'"' || c == u'`') { state = String; quote = c; }
            else if (c == u'/' && n == u'/') { state = LineComment; ++i; }
            else if (c == u'/' && n == u'*') { state = BlockComment; ++i; }
            else if (c == u'{' || c == u'(' || c == u'[') ++depth;
            else if (c == u'}' || c == u')' || c == u']') --depth;
            break;
        }
    }
    // Incomplete if braces are unmatched or a string/block-comment is still open.
    return depth <= 0 && state != String && state != BlockComment;
}

QJSValue Repl::complete(const QString& text, int cursor)
{
    // Clamp cursor into range.
    if (cursor < 0)
        cursor = 0;
    if (cursor > text.size())
        cursor = text.size();

    // Walk back over identifier chars [A-Za-z0-9_$] to find the token's start.
    auto isIdent = [](QChar c) {
        return c.isLetterOrNumber() || c == u'_' || c == u'$';
    };
    int start = cursor;
    while (start > 0 && isIdent(text.at(start - 1)))
        --start;
    const QString prefix = text.mid(start, cursor - start);

    // Resolve the object whose members to enumerate. When a '.' precedes the
    // token the user wants MEMBER completion: collect the dotted-identifier base
    // ending at that '.', evaluate it, and enumerate its members. Only a plain
    // identifier.chain is evaluated — anything else (brackets, operators,
    // spaces, a leading dot) bails to no candidates rather than risk evaluating
    // an arbitrary expression or falling back to (wrong) global completion.
    QJSValue base;
    bool scoped = false;   // member completion intended (a '.' precedes token)
    if (start > 0 && text.at(start - 1) == u'.') {
        scoped = true;
        int i = start - 1;              // index of the '.' before the token
        QStringList segs;
        while (true) {
            --i;                        // skip the '.', sit on the segment's last char
            const int segEnd = i + 1;
            while (i >= 0 && isIdent(text.at(i)))
                --i;
            if (i + 1 == segEnd)        // empty segment (leading/double dot) → bail
                break;
            segs.prepend(text.mid(i + 1, segEnd - (i + 1)));
            if (i < 0 || text.at(i) != u'.')
                break;                  // base chain ends (no further dot)
        }
        if (!segs.isEmpty()) {
            QJSValue v = m_engine.evaluate(segs.join(u'.'));
            if (!v.isError() && v.isObject())
                base = v;
        }
    } else {
        base = m_engine.globalObject();
    }

    // Enumerate matching names. An empty prefix against the global object would
    // list ~every global, so suppress that case; empty-prefix member completion
    // (obj.|) is allowed. A scoped base that didn't resolve leaves base invalid
    // (isObject() false) → no candidates.
    QList<QString> names;
    if (base.isObject() && !(prefix.isEmpty() && !scoped)) {
        QJSValueIterator it(base);
        while (it.hasNext()) {
            it.next();
            const QString name = it.name();
            if (name.startsWith(prefix))
                names.append(name);
        }
    }

    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());

    // Longest common prefix shared by all candidates (>= prefix).
    QString common = prefix;
    if (!names.isEmpty()) {
        common = names.first();
        for (const QString& n : names) {
            const int m = qMin(common.length(), n.length());
            int len = 0;
            while (len < m && common.at(len) == n.at(len))
                ++len;
            common = common.left(len);
            if (common.isEmpty())
                break;
        }
    }

    QJSValue obj = m_engine.newObject();
    obj.setProperty(QStringLiteral("start"), start);
    obj.setProperty(QStringLiteral("prefix"), prefix);
    obj.setProperty(QStringLiteral("common"), common);
    QJSValue arr = m_engine.newArray(names.size());
    for (int k = 0; k < names.size(); ++k)
        arr.setProperty(k, names[k]);
    obj.setProperty(QStringLiteral("candidates"), arr);
    return obj;
}
