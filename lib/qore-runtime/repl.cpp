#include "repl.h"

#include "hard-exit.h"
#include "js-call.h"

#include <QJSValue>
#include <QJSValueIterator>
#include <QList>
#include <QMetaObject>
#include <QMetaType>
#include <QMutex>
#include <QMutexLocker>
#include <QQmlEngine>
#include <QStringList>
#include <QtGlobal>

#include <algorithm>
#include <atomic>
#include <utility>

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
QMutex g_installMutex;
std::atomic<bool> g_installed { false };   // capture handler installed exactly once
QtMessageHandler g_prevHandler = nullptr;  // written before g_installed is set

void captureHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg)
{
    if (tp_sink) {
        tp_sink->append(msg);
        tp_sink->append(u'\n');
        return;
    }
    // Another thread can log between the two steps of the installation.
    if (!g_installed)
        QMutexLocker wait(&g_installMutex);
    // Defer to the host handler — but only if it's a *different* handler. When a
    // host installs none (e.g. the console-server embed), qInstallMessageHandler
    // returns nullptr/the default; guarding here (plus the g_installed flag in
    // evaluateLogged) stops a second install from setting g_prevHandler =
    // captureHandler, which would recurse forever on the next non-captured msg.
    if (g_prevHandler && g_prevHandler != captureHandler)
        g_prevHandler(type, ctx, msg);
}

// Recover the QMetaObject behind a JS value: an instance (`new QFile(...)`) via
// isQObject/toQObject, a wrapped class (the `QFile` global, a newQMetaObject
// wrapper) via isQMetaObject/toQMetaObject. nullptr for anything else — a plain
// JS object/function has no metaobject. Shared by complete/signature/schemaOf/
// interfaceOf, which all start from the same two-case recovery.
const QMetaObject* metaObjectOf(const QJSValue& v)
{
    if (QObject* qo = v.isQObject() ? v.toQObject() : nullptr)
        return qo->metaObject();
    return v.isQMetaObject() ? v.toQMetaObject() : nullptr;
}

// Attach a QMetaEnum's keys and their underlying ints to `target` as two
// parallel arrays in declaration order. One dialect for both reflection APIs:
// schemaOf uses it for an enum-typed property, interfaceOf for both those and
// the standalone `enums` walk.
void setEnumKeys(QQmlEngine& eng, QJSValue& target, const QMetaEnum& e)
{
    QJSValue vals = eng.newArray(e.keyCount());
    QJSValue nums = eng.newArray(e.keyCount());
    for (int k = 0; k < e.keyCount(); ++k) {
        vals.setProperty(k, QString::fromLatin1(e.key(k)));
        nums.setProperty(k, e.value(k));
    }
    target.setProperty(QStringLiteral("values"), vals);
    target.setProperty(QStringLiteral("numbers"), nums);
}
} // namespace

Repl::Repl(QQmlEngine& engine, QObject* parent)
    : QObject(parent), m_engine(engine) {}

QString Repl::evaluate(const QString& src)
{
    // Evaluate directly — do NOT route through runner's runJsEval, which calls
    // tracker.topLevelFinished() (the REPL keeps the loop alive via
    // disableAutoQuit instead).
    const JsOutcome outcome = evaluateJs(m_engine, src, QStringLiteral("<repl>"));
    const QJSValue r = outcome.value;

    if (outcome.threw) {
        // A hard-exit sentinel (QCommandLineParser::process() in JS mode —
        // plans/done/015-hard-exit.md) is not a real error; render it cleanly instead
        // of dumping the raw sentinel message. The REPL session continues: a
        // hard exit can't unwind out of a single eval here.
        const int code = r.isError()
            ? qorejs::hardExitCode(r.property("message").toString()) : -1;
        if (code >= 0)
            return QStringLiteral("[process() requested exit(%1) — session continues]")
                .arg(code);
        // REPL errors print but do not set the exit code — the session
        // continues. We show name + message only: the V4 stack for an inline
        // eval is just a noisy, URL-encoded `%entry@file:%3Crepl%3E:1` line.
        return QStringLiteral("Uncaught ") + outcome.summary();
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
        QMutexLocker lock(&g_installMutex);
        if (!g_installed) {
            g_prevHandler = qInstallMessageHandler(captureHandler);
            g_installed = true;
        }
    }

    // Stop capturing afterwards: async logs hit host stdout. Not simply null: the
    // snippet may be inside another evaluateLogged(), which goes on capturing.
    QString captured;
    QString* const outer = std::exchange(tp_sink, &captured);
    const QString result = evaluate(src);   // reuse the formatting/Promise logic
    tp_sink = outer;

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
            const JsOutcome v = evaluateJs(m_engine, segs.join(u'.'));
            if (!v.threw && v.value.isObject())
                base = v.value;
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

        // Wrapped Qt objects expose their API through the meta-object system,
        // not as enumerable JS props, so QJSValueIterator misses them (e.g.
        // `f.<TAB>` on a QFile instance, or `QFile.<TAB>` on the class). Recover
        // the QMetaObject for either an instance (newQObject) or the class
        // (newQMetaObject) and walk it. Read-only — keeps complete() pure.
        const QMetaObject* mo = metaObjectOf(base);
        if (mo) {
            // Mirror the iterator loop's prefix filter — meta names are only
            // candidates if they begin with the typed prefix.
            const auto addIf = [&](const QByteArray& n) {
                const QString name = QString::fromLatin1(n);
                if (name.startsWith(prefix))
                    names.append(name);
            };
            for (int i = 0; i < mo->methodCount(); ++i) {
                const QMetaMethod m = mo->method(i);
                if (m.access() == QMetaMethod::Public
                    && m.methodType() != QMetaMethod::Constructor)
                    addIf(m.name());
            }
            for (int i = 0; i < mo->propertyCount(); ++i) {
                const QMetaProperty p = mo->property(i);
                if (p.isReadable())
                    addIf(p.name());
            }
            for (int i = 0; i < mo->enumeratorCount(); ++i)   // enum type names
                addIf(mo->enumerator(i).name());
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

QJSValue Repl::signature(const QString& text, int cursor)
{
    QJSValue result = m_engine.newObject();
    result.setProperty(QStringLiteral("signatures"), m_engine.newArray(0));

    if (cursor < 0)
        cursor = 0;
    if (cursor > text.size())
        cursor = text.size();

    // Find the enclosing call: scan back from the cursor tracking paren depth.
    // The '(' that takes depth below 0 opens the call we're inside. Balanced
    // parens (a closed call) and text outside any call never go negative, so
    // openParen stays -1 → no signature. Parens inside string literals can
    // mislead this cheap scan (same limitation the isComplete balancer accepts).
    int depth = 0;
    int openParen = -1;
    for (int i = cursor - 1; i >= 0; --i) {
        const QChar c = text.at(i);
        if (c == u')')
            ++depth;
        else if (c == u'(') {
            if (depth == 0) {
                openParen = i;
                break;
            }
            --depth;
        }
    }
    if (openParen < 0)
        return result;

    // The callee is the dotted-identifier chain ending right before '('.
    auto isIdent = [](QChar c) {
        return c.isLetterOrNumber() || c == u'_' || c == u'$';
    };
    int i = openParen - 1;
    while (i >= 0 && text.at(i).isSpace())   // tolerate "foo ("
        --i;
    const int nameEnd = i + 1;
    while (i >= 0 && isIdent(text.at(i)))
        --i;
    const QString name = text.mid(i + 1, nameEnd - (i + 1));
    if (name.isEmpty())
        return result;   // '(' with no preceding identifier — not a call

    // Collect the dotted base before the name ("f.open" -> base "f").
    QStringList segs;
    if (i >= 0 && text.at(i) == u'.') {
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
    }

    // Resolve the base object and recover its QMetaObject (instance or class).
    // A bare global callee (no dotted base) that is itself a wrapped class means
    // a constructor call — `new QFile(` — so we surface the class's constructors
    // rather than a named method: moc names ctors after the C++ class (e.g.
    // "JsFile(QString)"), so name-matching against the JS callee would miss them.
    QJSValue base;
    bool ctorCall = false;
    if (segs.isEmpty()) {
        const JsOutcome v = evaluateJs(m_engine, name);
        if (!v.threw && v.value.isQMetaObject()) {
            base = v.value;
            ctorCall = true;
        } else {
            base = m_engine.globalObject();
        }
    } else {
        const JsOutcome v = evaluateJs(m_engine, segs.join(u'.'));
        if (v.threw || !v.value.isObject())
            return result;
        base = v.value;
    }
    const QMetaObject* mo = metaObjectOf(base);
    if (!mo)
        return result;   // not a Qt-wrapped callable (plain JS fn, etc.)

    const QByteArray needle = name.toLatin1();
    QList<QString> out;
    if (ctorCall) {
        // Constructors live in their own meta-object table (constructorCount/
        // constructor), separate from methodCount/method. Rebrand each with the
        // typed callee: moc's "JsFile(QString)" -> "QFile(QString)".
        for (int k = 0; k < mo->constructorCount(); ++k) {
            const QMetaMethod m = mo->constructor(k);
            if (m.access() != QMetaMethod::Public)
                continue;
            const QByteArray sig = m.methodSignature();
            const int p = sig.indexOf('(');
            out.append(name + QString::fromLatin1(p >= 0 ? sig.mid(p) : "()"));
        }
    } else {
        // Regular call: public Method/Slot (not Signal) whose name matches.
        // typeName() + methodSignature() -> "bool open(int)".
        for (int k = 0; k < mo->methodCount(); ++k) {
            const QMetaMethod m = mo->method(k);
            if (m.access() != QMetaMethod::Public)
                continue;
            const auto t = m.methodType();
            if (m.name() != needle || t == QMetaMethod::Signal)
                continue;
            const QByteArray tn = m.typeName();
            const QByteArray sig = m.methodSignature();
            out.append(QString::fromLatin1(tn.isEmpty() ? sig : tn + ' ' + sig));
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());

    result.setProperty(QStringLiteral("callee"), name);
    QJSValue arr = m_engine.newArray(out.size());
    for (int k = 0; k < out.size(); ++k)
        arr.setProperty(k, out[k]);
    result.setProperty(QStringLiteral("signatures"), arr);
    return result;
}

QJSValue Repl::schemaOf(const QJSValue& obj)
{
    QJSValue out = m_engine.newObject();   // {} for non-Qt values

    const QMetaObject* mo = metaObjectOf(obj);
    if (!mo)
        return out;

    // Map a QMetaProperty to a cli field-type string. An explicit switch, not a
    // QMetaType id range — the ids aren't contiguous by family (QString is 10,
    // would fall in any `>= Int` range), so a range would misclassify. Enum is
    // detected separately (isEnumType) before this is reached.
    const auto typeOf = [](const QMetaProperty& p) -> QString {
        const int id = p.metaType().id();
        switch (id) {
        case QMetaType::Bool:
            return QStringLiteral("bool");
        case QMetaType::Float:
        case QMetaType::Double:
            return QStringLiteral("float");
        case QMetaType::Int:
        case QMetaType::UInt:
        case QMetaType::LongLong:
        case QMetaType::ULongLong:
        case QMetaType::Short:
        case QMetaType::UShort:
        case QMetaType::Long:
        case QMetaType::ULong:
        case QMetaType::Char:
        case QMetaType::UChar:
        case QMetaType::SChar:
            return QStringLiteral("int");
        default:
            return QStringLiteral("string");
        }
    };

    for (int i = 0; i < mo->propertyCount(); ++i) {
        const QMetaProperty p = mo->property(i);
        if (!p.isReadable())
            continue;
        const QString name = QString::fromLatin1(p.name());
        const bool isEnum = p.isEnumType();
        QJSValue field = m_engine.newObject();
        field.setProperty(QStringLiteral("type"),
                          isEnum ? QStringLiteral("enum") : typeOf(p));
        // `values` = key NAMES (QMetaEnum::key, declaration order) — the
        // display/validation set. `numbers` = the matching underlying ints
        // (QMetaEnum::value), same order. A Qt enum property READS as its int
        // from JS, so the cli.qobject backend needs `numbers` to map int<->key
        // and round-trip an enum by its key string (like array/sql enums).
        if (isEnum)
            setEnumKeys(m_engine, field, p.enumerator());
        field.setProperty(QStringLiteral("readOnly"), !p.isWritable());
        // NOTIFY signal name (open-q "onChanged"): lets a view subscribe to
        // out-of-band property changes by connecting the signal from JS. Plain
        // attribute on the extensible field bag — non-notify consumers ignore.
        if (p.hasNotifySignal())
            field.setProperty(QStringLiteral("notify"),
                              QString::fromLatin1(p.notifySignal().name()));
        out.setProperty(name, field);
    }
    return out;
}

QJSValue Repl::interfaceOf(const QJSValue& obj, bool includeInherited)
{
    QJSValue out = m_engine.newObject();
    QJSValue props = m_engine.newArray();
    QJSValue sigs = m_engine.newArray();
    QJSValue meths = m_engine.newArray();
    QJSValue enums = m_engine.newArray();
    quint32 nProps = 0, nSigs = 0, nMeths = 0, nEnums = 0;
    out.setProperty(QStringLiteral("typeName"), QString());
    out.setProperty(QStringLiteral("properties"), props);
    out.setProperty(QStringLiteral("signals"), sigs);
    out.setProperty(QStringLiteral("methods"), meths);
    out.setProperty(QStringLiteral("enums"), enums);

    const QMetaObject* mo = metaObjectOf(obj);
    if (!mo)
        return out;   // non-Qt value: the empty descriptor
    out.setProperty(QStringLiteral("typeName"), QString::fromLatin1(mo->className()));

    // Declared-only by default: the *Offset() accessors skip everything the base
    // metaobject contributed, which for a QML document type is exactly its own
    // declarations (no objectName / destroyed / deleteLater / objectNameChanged).
    const int propFrom = includeInherited ? 0 : mo->propertyOffset();
    const int methFrom = includeInherited ? 0 : mo->methodOffset();
    const int enumFrom = includeInherited ? 0 : mo->enumeratorOffset();

    // A property's NOTIFY signal is implied by `properties[].notify`; listing it
    // again under `signals` would make the proxy codegen declare a signal next to
    // the property that already generates it. Collect the indices first, skip
    // them in the method walk below. Notify signals of *inherited* properties are
    // collected too, so declared-only mode can't leak one back in.
    QList<int> notifyIdx;
    for (int i = 0; i < mo->propertyCount(); ++i) {
        const QMetaProperty p = mo->property(i);
        if (p.hasNotifySignal())
            notifyIdx.append(p.notifySignalIndex());
    }

    for (int i = propFrom; i < mo->propertyCount(); ++i) {
        const QMetaProperty p = mo->property(i);
        if (!p.isReadable())
            continue;
        QJSValue d = m_engine.newObject();
        d.setProperty(QStringLiteral("name"), QString::fromLatin1(p.name()));
        // The RAW metaobject type name ("QString"/"double"/"bool"/"QVariant"),
        // not schemaOf's cli field-type vocabulary — this is the wire contract
        // (tui-remote §7 PropertyDesc.type). Mapping to a QML keyword (double ->
        // real) belongs to the client-side proxy codegen, not here.
        d.setProperty(QStringLiteral("type"), QString::fromLatin1(p.typeName()));
        d.setProperty(QStringLiteral("writable"), p.isWritable());
        // CONSTANT: no NOTIFY by design — send once in the initial dump, never
        // stream. A non-constant property with no NOTIFY *cannot* stream, which
        // is what lets a serving host warn about a will-go-stale value.
        d.setProperty(QStringLiteral("constant"), p.isConstant());
        if (p.hasNotifySignal())
            d.setProperty(QStringLiteral("notify"),
                          QString::fromLatin1(p.notifySignal().name()));
        if (p.isEnumType()) {
            const QMetaEnum e = p.enumerator();
            d.setProperty(QStringLiteral("enumType"), QString::fromLatin1(e.name()));
            setEnumKeys(m_engine, d, e);
        }
        props.setProperty(nProps++, d);
    }

    for (int i = methFrom; i < mo->methodCount(); ++i) {
        const QMetaMethod m = mo->method(i);
        if (m.access() != QMetaMethod::Public)
            continue;
        const auto t = m.methodType();
        if (t == QMetaMethod::Constructor)
            continue;
        const bool isSignal = (t == QMetaMethod::Signal);
        if (isSignal && notifyIdx.contains(i))
            continue;
        QJSValue d = m_engine.newObject();
        d.setProperty(QStringLiteral("name"), QString::fromLatin1(m.name()));
        d.setProperty(QStringLiteral("signature"),
                      QString::fromLatin1(m.methodSignature()));
        // moc drops parameter *names* for C++ methods (they come back empty);
        // the QML-generated metaobject keeps them. Emit whatever is there and let
        // a codegen synthesize a0/a1 for the empty case.
        const QList<QByteArray> pnames = m.parameterNames();
        QJSValue args = m_engine.newArray(m.parameterCount());
        for (int a = 0; a < m.parameterCount(); ++a) {
            QJSValue arg = m_engine.newObject();
            arg.setProperty(QStringLiteral("name"),
                            QString::fromLatin1(a < pnames.size() ? pnames.at(a) : QByteArray()));
            arg.setProperty(QStringLiteral("type"),
                            QString::fromLatin1(m.parameterTypeName(a)));
            args.setProperty(a, arg);
        }
        d.setProperty(QStringLiteral("args"), args);
        if (isSignal) {
            sigs.setProperty(nSigs++, d);
        } else {
            d.setProperty(QStringLiteral("returnType"),
                          QString::fromLatin1(m.typeName()));
            meths.setProperty(nMeths++, d);
        }
    }

    for (int i = enumFrom; i < mo->enumeratorCount(); ++i) {
        const QMetaEnum e = mo->enumerator(i);
        QJSValue d = m_engine.newObject();
        d.setProperty(QStringLiteral("name"), QString::fromLatin1(e.name()));
        d.setProperty(QStringLiteral("scoped"), e.isScoped());
        d.setProperty(QStringLiteral("flag"), e.isFlag());
        setEnumKeys(m_engine, d, e);
        enums.setProperty(nEnums++, d);
    }

    return out;
}
