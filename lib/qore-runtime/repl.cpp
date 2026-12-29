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

// --- what is printed during an evaluation -------------------------------
// console.log() goes through the message handler of the process. evaluateLogged() puts one of its own
// in front, which takes what this thread prints while `tp_sink` is set and passes on the rest.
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
    // Null if the host had none. Never to itself, that would not end.
    if (g_prevHandler && g_prevHandler != captureHandler)
        g_prevHandler(type, ctx, msg);
}

// The metaobject of an instance (`new QFile(...)`) or of a wrapped class (the global `QFile`), null
// for anything else.
const QMetaObject* metaObjectOf(const QJSValue& v)
{
    if (QObject* qo = v.isQObject() ? v.toQObject() : nullptr)
        return qo->metaObject();
    return v.isQMetaObject() ? v.toQMetaObject() : nullptr;
}

// The keys of an enum and their numbers, as two arrays in the order of declaration.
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
    // Not runJsEval(), which tells the tracker that the top level has finished.
    const JsOutcome outcome = evaluateJs(m_engine, src, QStringLiteral("<repl>"));
    const QJSValue r = outcome.value;

    if (outcome.threw) {
        // process() of a QCommandLineParser wants to end the program (lib/qore-core/hard-exit.h).
        // The session goes on.
        const int code = qorejs::hardExitCode(r);
        if (code >= 0)
            return QStringLiteral("[process() requested exit(%1) — session continues]")
                .arg(code);
        // Without the stack: for what is typed here it only says "%entry@file:%3Crepl%3E:1".
        return QStringLiteral("Uncaught ") + outcome.summary();
    }

    // What a Promise comes to is printed when it settles.
    if (r.property("then").isCallable()) {
        // Called from C++, .then() would never fire: it has to run in an evaluate() (quirk #33). So
        // the promise goes in through a global, deleted at once (`this` is the global object there).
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

    if (r.isUndefined())
        return {};

    return r.toString();
}

QJSValue Repl::evaluateLogged(const QString& src)
{
    // Once, and by a flag: `g_prevHandler` is null for a host without a handler, and a second
    // installation would find our own there.
    if (!g_installed) {
        QMutexLocker lock(&g_installMutex);
        if (!g_installed) {
            g_prevHandler = qInstallMessageHandler(captureHandler);
            g_installed = true;
        }
    }

    // Back to what was set before, not to null: this may run inside another evaluateLogged().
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
    return depth <= 0 && state != String && state != BlockComment;
}

QJSValue Repl::complete(const QString& text, int cursor)
{
    if (cursor < 0)
        cursor = 0;
    if (cursor > text.size())
        cursor = text.size();

    auto isIdent = [](QChar c) {
        return c.isLetterOrNumber() || c == u'_' || c == u'$';
    };
    int start = cursor;
    while (start > 0 && isIdent(text.at(start - 1)))
        --start;
    const QString prefix = text.mid(start, cursor - start);

    // After a '.' the members of what is before it. Only a chain of identifiers is evaluated. For
    // anything else there are no candidates: running it could do something, and globals would be wrong.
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

    // `base` is no object if it could not be resolved: no candidates.
    QList<QString> names;
    if (base.isObject() && !(prefix.isEmpty() && !scoped)) {
        QJSValueIterator it(base);
        while (it.hasNext()) {
            it.next();
            const QString name = it.name();
            if (name.startsWith(prefix))
                names.append(name);
        }

        // The members of a Qt object are in its metaobject, the iterator does not see them.
        const QMetaObject* mo = metaObjectOf(base);
        if (mo) {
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

    // The '(' that is still open at the cursor. One in a string literal misleads this scan.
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

    // The chain of identifiers before it.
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

    // What is before the name: "f.open" -> "f".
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

    // A name without a base that is a wrapped class is a constructor call, `new QFile(`. moc names
    // constructors after the C++ class (JsFile), so they are not found by name.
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
        // In a table of their own, and renamed to what was typed: "JsFile(QString)" -> "QFile(QString)".
        for (int k = 0; k < mo->constructorCount(); ++k) {
            const QMetaMethod m = mo->constructor(k);
            if (m.access() != QMetaMethod::Public)
                continue;
            const QByteArray sig = m.methodSignature();
            const int p = sig.indexOf('(');
            out.append(name + QString::fromLatin1(p >= 0 ? sig.mid(p) : "()"));
        }
    } else {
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

    // By a switch, not by a range of ids: those are not in order of kind. Enums are told apart before.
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
        if (isEnum)
            setEnumKeys(m_engine, field, p.enumerator());
        field.setProperty(QStringLiteral("readOnly"), !p.isWritable());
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

    const int propFrom = includeInherited ? 0 : mo->propertyOffset();
    const int methFrom = includeInherited ? 0 : mo->methodOffset();
    const int enumFrom = includeInherited ? 0 : mo->enumeratorOffset();

    // The NOTIFY signals to leave out, those of inherited properties too.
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
        d.setProperty(QStringLiteral("type"), QString::fromLatin1(p.typeName()));
        d.setProperty(QStringLiteral("writable"), p.isWritable());
        // Neither constant nor with a NOTIFY signal: its changes cannot be streamed, a host warns.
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
