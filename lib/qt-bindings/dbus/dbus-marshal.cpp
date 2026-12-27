#include "dbus-marshal.h"

#include "js-args.h"
#include "js-dbus-variant.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusSignature>
#include <QDBusVariant>
#include <QHash>
#include <QJSEngine>
#include <QJSValueIterator>

#include <algorithm>
#include <cmath>
#include <limits>

namespace DbusMarshal {
namespace detail {

QJSValue convertVariant(QJSEngine* engine, const QVariant& v);

QJSValue convertList(QJSEngine* engine, const QVariantList& list)
{
    QJSValue arr = engine->newArray(quint32(list.size()));
    for (qsizetype i = 0; i < list.size(); ++i)
        arr.setProperty(quint32(i), convertVariant(engine, list[i]));
    return arr;
}

// -----------------------------------------------------------------------------
// Read one element from arg using its D-Bus type signature so the right
// typed extraction operator is called. operator>>(QVariant&) only works
// for the 'v' (variant) type; calling it on plain types (e.g. 'i') crashes.
QJSValue readElement(QJSEngine* engine, const QDBusArgument& arg);

QJSValue convertDbusArgument(QJSEngine* engine, const QDBusArgument& arg)
{
    switch (arg.currentType()) {
    case QDBusArgument::ArrayType: {
        QJSValue arr = engine->newArray(0);
        quint32 idx = 0;

        arg.beginArray();
        while (!arg.atEnd())
            arr.setProperty(idx++, readElement(engine, arg));
        arg.endArray();

        arr.setProperty(QStringLiteral("length"), idx);
        return arr;
    }

    case QDBusArgument::MapType: {
        QJSValue obj = engine->newObject();

        arg.beginMap();
        while (!arg.atEnd()) {
            arg.beginMapEntry();
            QJSValue key = readElement(engine, arg);
            QJSValue val = readElement(engine, arg);
            arg.endMapEntry();
            obj.setProperty(key.toString(), val);
        }
        arg.endMap();

        return obj;
    }

    case QDBusArgument::StructureType: {
        QJSValue arr = engine->newArray(0);
        quint32 idx = 0;

        arg.beginStructure();
        while (!arg.atEnd())
            arr.setProperty(idx++, readElement(engine, arg));
        arg.endStructure();

        arr.setProperty(QStringLiteral("length"), idx);
        return arr;
    }

    default:
        return readElement(engine, arg);
    }
}

QJSValue readElement(QJSEngine* engine, const QDBusArgument& arg)
{
    // Dispatch on the D-Bus type signature of the current element so we call
    // the right typed operator>> instead of the variant-only QVariant overload.
    const QString sig = arg.currentSignature();
    if (sig.isEmpty())
        return QJSValue();

    const QChar t = sig[0];
    if (t == QLatin1Char('b')) { bool v;            arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('y')) { uchar v;           arg >> v; return engine->toScriptValue(uint(v)); }
    if (t == QLatin1Char('n')) { short v;           arg >> v; return engine->toScriptValue(int(v)); }
    if (t == QLatin1Char('q')) { ushort v;          arg >> v; return engine->toScriptValue(uint(v)); }
    if (t == QLatin1Char('i')) { int v;             arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('u')) { uint v;            arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('x')) { qlonglong v;       arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('t')) { qulonglong v;      arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('d')) { double v;          arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('s')) { QString v;         arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('o')) { QDBusObjectPath v; arg >> v; return engine->toScriptValue(v.path()); }
    if (t == QLatin1Char('g')) { QDBusSignature v;  arg >> v; return engine->toScriptValue(v.signature()); }
    if (t == QLatin1Char('v')) { QDBusVariant v;    arg >> v; return convertVariant(engine, v.variant()); }
    // Qt reports `ay` and `as` as BasicType (they demarshal to QByteArray /
    // QStringList), so convertDbusArgument's default branch lands here for
    // them: handle them HERE, or the two functions recurse until the stack
    // overflows. `ay` -> ArrayBuffer (the binary-data convention).
    if (sig == QLatin1String("ay")) { QByteArray v;  arg >> v; return engine->toScriptValue(toScript(v)); }
    // `as` -> a real array, which a QStringList is not in V4 (quirk #10).
    if (sig == QLatin1String("as")) { QStringList v; arg >> v; return convertVariant(engine, v); }

    // Containers: convertDbusArgument. Anything it would bounce back here is
    // consumed as a variant instead, so a type neither knows cannot loop.
    const QDBusArgument::ElementType et = arg.currentType();
    if (et == QDBusArgument::ArrayType || et == QDBusArgument::MapType
        || et == QDBusArgument::StructureType)
        return convertDbusArgument(engine, arg);
    const QVariant rest = arg.asVariant();
    return rest.metaType() == QMetaType::fromType<QDBusArgument>()
        ? QJSValue() : convertVariant(engine, rest);
}

QJSValue convertVariant(QJSEngine* engine, const QVariant& v)
{
    // Complex D-Bus types (arrays, dicts, structs) arrive as QDBusArgument.
    if (v.metaType() == QMetaType::fromType<QDBusArgument>())
        return convertDbusArgument(engine, v.value<QDBusArgument>());

    switch (v.typeId()) {
    case QMetaType::Bool:         return engine->toScriptValue(v.toBool());
    // y/n/q: without these a top-level byte/int16/uint16 fell through to
    // the toString() fallback below and reached JS as a string.
    case QMetaType::UChar:
    case QMetaType::Short:
    case QMetaType::UShort:
    case QMetaType::Int:          return engine->toScriptValue(v.toInt());
    case QMetaType::UInt:         return engine->toScriptValue(v.toUInt());
    case QMetaType::LongLong:     return engine->toScriptValue(v.toLongLong());
    case QMetaType::ULongLong:    return engine->toScriptValue(v.toULongLong());
    case QMetaType::Double:       return engine->toScriptValue(v.toDouble());
    case QMetaType::QString:      return engine->toScriptValue(v.toString());
    case QMetaType::QByteArray:   return engine->toScriptValue(toScript(v.toByteArray()));

    case QMetaType::QStringList: {
        const auto sl = v.toStringList();
        QJSValue arr = engine->newArray(quint32(sl.size()));

        for (qsizetype i = 0; i < sl.size(); ++i)
            arr.setProperty(quint32(i), engine->toScriptValue(sl[i]));

        return arr;
    }

    case QMetaType::QVariantList:
        return convertList(engine, v.toList());

    case QMetaType::QVariantMap: {
        const auto map = v.toMap();
        QJSValue obj = engine->newObject();

        for (auto it = map.cbegin(); it != map.cend(); ++it)
            obj.setProperty(it.key(), convertVariant(engine, it.value()));

        return obj;
    }

    default:
        break;
    }

    // D-Bus-specific value types
    if (v.canConvert<QDBusObjectPath>())
        return engine->toScriptValue(v.value<QDBusObjectPath>().path());

    if (v.canConvert<QDBusSignature>())
        return engine->toScriptValue(v.value<QDBusSignature>().signature());

    if (v.canConvert<QDBusVariant>())
        return convertVariant(engine, v.value<QDBusVariant>().variant());

    return engine->toScriptValue(v.toString());
}

// A D-Bus object path: must start with '/', have no empty segments ("//"),
// and use only [A-Za-z0-9_] per segment ("/" alone is valid).
bool isNameChar(QChar c)
{
    return (c >= u'A' && c <= u'Z') || (c >= u'a' && c <= u'z')
        || (c >= u'0' && c <= u'9') || c == u'_';
}

bool isValidObjectPath(const QString& p)
{
    if (!p.startsWith(QLatin1Char('/')))
        return false;
    if (p.size() == 1)
        return true;
    if (p.endsWith(QLatin1Char('/')))
        return false;
    const auto parts = QStringView{p}.mid(1).split(QLatin1Char('/'));
    for (const auto& seg : parts) {
        if (seg.isEmpty())
            return false;
        for (const QChar c : seg)
            if (!isNameChar(c))
                return false;
    }
    return true;
}

// Extract an integral double that T can hold; never rounds.
template <typename T>
bool integralNumber(const QJSValue& v, QVariant* out, QString* err, char code)
{
    if (!v.isNumber()) {
        *err = QStringLiteral("expected a number for D-Bus type '%1'").arg(QChar::fromLatin1(code));
        return false;
    }
    // One above the maximum: that of a 64-bit type is no double, and rounds up.
    const double min = double(std::numeric_limits<T>::min());
    const double end = std::ldexp(1.0, std::numeric_limits<T>::digits);
    const double d = v.toNumber();
    if (std::isnan(d) || std::trunc(d) != d || d < min || d >= end) {
        *err = QStringLiteral("%1 is not an integral value in [%2, %3] for D-Bus type '%4'")
                   .arg(d).arg(std::numeric_limits<T>::min()).arg(std::numeric_limits<T>::max())
                   .arg(QChar::fromLatin1(code));
        return false;
    }
    // fromValue: QVariant(ushort) would pick the int constructor and send
    // y/n/q as "i".
    *out = QVariant::fromValue(static_cast<T>(d));
    return true;
}

// libdbus ends a text at its first NUL.
bool isText(const QString& s, QString* err)
{
    if (!s.contains(QChar(u'\0')))
        return true;
    *err = QStringLiteral("a D-Bus text cannot contain a NUL character");
    return false;
}

} // namespace detail

// -----------------------------------------------------------------------------

QJSValue convertVariant(QJSEngine* engine, const QVariant& v)
{
    return detail::convertVariant(engine, v);
}

static bool isSignature(const QString& s);

bool jsValueToArgument(const QJSValue& v, QChar dbusType,
                       QVariant* out, QString* err)
{
    const char t = dbusType.toLatin1();
    switch (t) {
    case 'b':
        *out = QVariant(v.toBool());
        return true;
    case 'y': return detail::integralNumber<uchar>(v, out, err, t);
    case 'n': return detail::integralNumber<short>(v, out, err, t);
    case 'q': return detail::integralNumber<ushort>(v, out, err, t);
    case 'i': return detail::integralNumber<int>(v, out, err, t);
    case 'u': return detail::integralNumber<uint>(v, out, err, t);
    case 'x': return detail::integralNumber<qlonglong>(v, out, err, t);
    case 't': return detail::integralNumber<qulonglong>(v, out, err, t);
    case 'd': {
        if (!v.isNumber()) {
            *err = QStringLiteral("expected a number for D-Bus type 'd'");
            return false;
        }
        const double d = v.toNumber();
        if (std::isnan(d) || std::isinf(d)) {
            *err = QStringLiteral("D-Bus type 'd' cannot carry %1").arg(v.toString());
            return false;
        }
        *out = QVariant(d);
        return true;
    }
    case 's':
        if (!v.isString()) {
            *err = QStringLiteral("expected a string for D-Bus type 's'");
            return false;
        }
        *out = QVariant(v.toString());
        return detail::isText(v.toString(), err);
    case 'o': {
        if (!v.isString()) {
            *err = QStringLiteral("expected an object path string for D-Bus type 'o'");
            return false;
        }
        const QString p = v.toString();
        if (!detail::isValidObjectPath(p)) {
            *err = QStringLiteral("'%1' is not a valid D-Bus object path").arg(p);
            return false;
        }
        *out = QVariant::fromValue(QDBusObjectPath(p));
        return true;
    }
    case 'g': {
        if (!v.isString()) {
            *err = QStringLiteral("expected a signature string for D-Bus type 'g'");
            return false;
        }
        if (!isSignature(v.toString())) {
            *err = QStringLiteral("'%1' is not a D-Bus signature").arg(v.toString());
            return false;
        }
        *out = QVariant::fromValue(QDBusSignature(v.toString()));
        return true;
    }
    default:
        *err = QStringLiteral("unsupported D-Bus type code '%1'").arg(dbusType);
        return false;
    }
}

// -----------------------------------------------------------------------------
// Container encoding (JS -> wire, for calls with an explicit signature).

namespace {

constexpr QStringView kBasicTypes = u"ybnqiuxtdsogh";

// Length of the complete type starting at `pos`; 0 when malformed.
qsizetype completeTypeLength(QStringView sig, qsizetype pos, int depth = 0,
                             bool dictEntry = false)
{
    if (pos >= sig.size() || depth > 32)
        return 0;
    const QChar c = sig[pos];
    if (c == u'a') {
        const bool dict = pos + 1 < sig.size() && sig[pos + 1] == u'{';
        const qsizetype n = completeTypeLength(sig, pos + 1, depth + 1, dict);
        return n ? n + 1 : 0;
    }
    if (c == u'(' || (c == u'{' && dictEntry)) {
        const QChar close = c == u'(' ? u')' : u'}';
        if (c == u'{' && (pos + 1 >= sig.size() || !kBasicTypes.contains(sig[pos + 1])))
            return 0;
        qsizetype i = pos + 1, members = 0;
        while (i < sig.size() && sig[i] != close) {
            const qsizetype n = completeTypeLength(sig, i, depth + 1);
            if (!n)
                return 0;
            i += n;
            ++members;
        }
        if (i >= sig.size() || members == 0 || (c == u'{' && members != 2))
            return 0;
        return i + 1 - pos;
    }
    return c == u'v' || kBasicTypes.contains(c) ? 1 : 0;
}

// The metatype Qt marshals as exactly `sig` — what beginArray()/beginMap()
// need to declare an element type (and to write an empty container).
QMetaType metaTypeFor(const QString& sig)
{
    static const QHash<QString, QMetaType> table = [] {
        const QMetaType candidates[] = {
            QMetaType::fromType<uchar>(), QMetaType::fromType<bool>(),
            QMetaType::fromType<short>(), QMetaType::fromType<ushort>(),
            QMetaType::fromType<int>(), QMetaType::fromType<uint>(),
            QMetaType::fromType<qlonglong>(), QMetaType::fromType<qulonglong>(),
            QMetaType::fromType<double>(), QMetaType::fromType<QString>(),
            QMetaType::fromType<QDBusObjectPath>(), QMetaType::fromType<QDBusSignature>(),
            QMetaType::fromType<QDBusVariant>(), QMetaType::fromType<QByteArray>(),
            QMetaType::fromType<QStringList>(), QMetaType::fromType<QVariantList>(),
            QMetaType::fromType<QVariantMap>(), QMetaType::fromType<QByteArrayList>(),
            QMetaType::fromType<QList<QDBusObjectPath>>(),
            QMetaType::fromType<QList<bool>>(), QMetaType::fromType<QList<short>>(),
            QMetaType::fromType<QList<ushort>>(), QMetaType::fromType<QList<int>>(),
            QMetaType::fromType<QList<uint>>(), QMetaType::fromType<QList<qlonglong>>(),
            QMetaType::fromType<QList<qulonglong>>(), QMetaType::fromType<QList<double>>(),
        };
        QHash<QString, QMetaType> t;
        for (const QMetaType& mt : candidates) {
            const char* s = QDBusMetaType::typeToSignature(mt);
            if (s && !t.contains(QLatin1String(s)))
                t.insert(QString::fromLatin1(s), mt);
        }
        return t;
    }();
    return table.value(sig);
}

bool bytesFrom(const QJSValue& v, QByteArray* out, QString* err)
{
    if (v.isString()) {
        *out = v.toString().toUtf8();
        return true;
    }
    if (const auto bytes = bytesOf(v)) {
        *out = *bytes;
        return true;
    }
    if (v.isArray()) {
        const quint32 n = v.property(QStringLiteral("length")).toUInt();
        out->clear();
        out->reserve(n);
        for (quint32 i = 0; i < n; ++i) {
            QVariant b;
            if (!jsValueToArgument(v.property(i), u'y', &b, err))
                return false;
            out->append(char(b.value<uchar>()));
        }
        return true;
    }
    *err = QStringLiteral("expected an ArrayBuffer, a string or an array of bytes for D-Bus type 'ay'");
    return false;
}

// A value that is known to fit its type. It is worked out in full before the first
// byte is written: libdbus aborts the process over an array or a dict entry that was
// begun and not finished.
struct Encoded {
    QString        type;
    QVariant       scalar;     // a basic type, a variant or "ay"
    QList<Encoded> items;      // of an array or a struct; of a dict: key, value, key, ...
};

// Keys are strings in JS: one for a numeric type is read as JS reads a number
// ("0xffff" too), one for a boolean is "true" or "false".
bool keyFrom(const QString& name, const QString& t, QJSValue* key, QString* err)
{
    if (t == u"s" || t == u"o" || t == u"g") {
        *key = name;
        return true;
    }
    bool ok = false;
    if (t == u"b") {
        ok = name == u"true" || name == u"false";
        *key = name == u"true";
    } else if (name.startsWith(u"0x", Qt::CaseInsensitive)) {
        *key = double(name.toULongLong(&ok, 16));
    } else {
        *key = name.toDouble(&ok);
    }
    if (!ok)
        *err = QStringLiteral("not a value of D-Bus type '%1'").arg(t);
    return ok;
}

// The bus closes the connection of a sender whose message is nested deeper.
constexpr int kMaxContainers = 64;

bool withinDepth(int containers, QString* err)
{
    if (containers <= kMaxContainers)
        return true;
    *err = QStringLiteral("nested too deeply for D-Bus");
    return false;
}

const JsDBusVariant* typedValue(const QJSValue& v)
{
    return v.isQObject() ? qobject_cast<const JsDBusVariant*>(v.toQObject()) : nullptr;
}

bool variantContent(const QJSValue& v, int containers, QVariant* out, QString* err);

// `containers`: how many are around the value. The signature limits only those it names,
// a value inside a variant brings its own and can contain itself.
bool encode(const QJSValue& v, const QString& t, int containers, Encoded* out, QString* err)
{
    out->type = t;
    if (!withinDepth(containers, err))
        return false;
    if (t == u"v") {
        QVariant content;
        if (!variantContent(v, containers + 1, &content, err))
            return false;
        out->scalar = QVariant::fromValue(QDBusVariant(content));
        return true;
    }
    if (typedValue(v)) {
        *err = QStringLiteral("a QDBusVariant fits only the D-Bus type 'v', not '%1'").arg(t);
        return false;
    }
    if (t.size() == 1)
        return jsValueToArgument(v, t[0], &out->scalar, err);
    if (t == u"ay") {
        QByteArray b;
        if (!bytesFrom(v, &b, err))
            return false;
        out->scalar = b;
        return true;
    }
    if (t.startsWith(u"a{")) {
        const QString k = t.mid(2, 1), val = t.mid(3, t.size() - 4);
        if (!metaTypeFor(val).isValid()) {
            *err = QStringLiteral("dict '%1': element types without a Qt metatype "
                                  "(e.g. structs) are not supported").arg(t);
            return false;
        }
        if (!v.isObject() || v.isArray()) {
            *err = QStringLiteral("expected an object for D-Bus type '%1'").arg(t);
            return false;
        }
        QJSValueIterator it(v);
        while (it.hasNext()) {
            it.next();
            QJSValue key;
            Encoded ek, ev;
            if (!keyFrom(it.name(), k, &key, err) || !encode(key, k, containers + 2, &ek, err)
                || !encode(it.value(), val, containers + 2, &ev, err)) {
                *err = QStringLiteral("key '%1': %2").arg(it.name(), *err);
                return false;
            }
            out->items << ek << ev;
        }
        return true;
    }
    if (t.startsWith(u'a')) {
        const QString el = t.mid(1);
        if (!metaTypeFor(el).isValid()) {
            *err = QStringLiteral("array '%1': element type '%2' has no Qt metatype "
                                  "(arrays of structs are not supported)").arg(t, el);
            return false;
        }
        if (!v.isArray()) {
            *err = QStringLiteral("expected an array for D-Bus type '%1'").arg(t);
            return false;
        }
        const quint32 n = v.property(QStringLiteral("length")).toUInt();
        for (quint32 i = 0; i < n; ++i) {
            Encoded item;
            if (!encode(v.property(i), el, containers + 1, &item, err)) {
                *err = QStringLiteral("[%1]: %2").arg(i).arg(*err);
                return false;
            }
            out->items << item;
        }
        return true;
    }
    if (t.startsWith(u'(')) {
        if (!v.isArray()) {
            *err = QStringLiteral("expected an array of members for D-Bus struct '%1'").arg(t);
            return false;
        }
        QStringList members;
        if (!splitSignature(t.mid(1, t.size() - 2), &members, err))
            return false;
        if (v.property(QStringLiteral("length")).toUInt() != quint32(members.size())) {
            *err = QStringLiteral("struct '%1' needs %2 members").arg(t).arg(members.size());
            return false;
        }
        for (qsizetype i = 0; i < members.size(); ++i) {
            Encoded item;
            if (!encode(v.property(quint32(i)), members[i], containers + 1, &item, err))
                return false;
            out->items << item;
        }
        return true;
    }
    *err = QStringLiteral("unsupported D-Bus type '%1'").arg(t);
    return false;
}

void write(QDBusArgument& arg, const Encoded& e)
{
    const QVariant& s = e.scalar;
    if (e.type == u"ay") {
        arg << s.toByteArray();
    } else if (e.type.startsWith(u"a{")) {
        arg.beginMap(metaTypeFor(e.type.mid(2, 1)),
                     metaTypeFor(e.type.mid(3, e.type.size() - 4)));
        for (qsizetype i = 0; i < e.items.size(); i += 2) {
            arg.beginMapEntry();
            write(arg, e.items[i]);
            write(arg, e.items[i + 1]);
            arg.endMapEntry();
        }
        arg.endMap();
    } else if (e.type.startsWith(u'a')) {
        arg.beginArray(metaTypeFor(e.type.mid(1)));
        for (const Encoded& item : e.items)
            write(arg, item);
        arg.endArray();
    } else if (e.type.startsWith(u'(')) {
        arg.beginStructure();
        for (const Encoded& item : e.items)
            write(arg, item);
        arg.endStructure();
    } else {
        switch (e.type[0].toLatin1()) {
        case 'y': arg << s.value<uchar>(); break;
        case 'b': arg << s.toBool(); break;
        case 'n': arg << s.value<short>(); break;
        case 'q': arg << s.value<ushort>(); break;
        case 'i': arg << s.toInt(); break;
        case 'u': arg << s.toUInt(); break;
        case 'x': arg << s.toLongLong(); break;
        case 't': arg << s.toULongLong(); break;
        case 'd': arg << s.toDouble(); break;
        case 's': arg << s.toString(); break;
        case 'o': arg << s.value<QDBusObjectPath>(); break;
        case 'g': arg << s.value<QDBusSignature>(); break;
        case 'v': arg << s.value<QDBusVariant>(); break;
        }
    }
}

bool encodeTo(const QJSValue& v, const QString& t, int containers, QVariant* out, QString* err)
{
    Encoded e;
    if (!encode(v, t, containers, &e, err))
        return false;
    if (e.scalar.isValid()) {               // QByteArray marshals as ay itself
        *out = e.scalar;
        return true;
    }
    QDBusArgument arg;
    write(arg, e);
    *out = QVariant::fromValue(arg);
    return true;
}

bool natural(const QJSValue& v, int containers, QVariant* out, QString* err)
{
    if (!withinDepth(containers, err))
        return false;
    if (typedValue(v)) {                                    // v
        QVariant content;
        if (!variantContent(v, containers + 1, &content, err))
            return false;
        *out = QVariant::fromValue(QDBusVariant(content));
        return true;
    }
    if (v.isUndefined() || v.isNull() || v.isCallable()) {
        *err = QStringLiteral("%1 has no D-Bus form")
                   .arg(v.isCallable() ? QStringLiteral("a function") : v.toString());
        return false;
    }
    if (const auto bytes = bytesOf(v)) {
        *out = *bytes;
        return true;
    }
    if (v.isArray()) {                                      // av
        QVariantList list;
        const quint32 n = v.property(QStringLiteral("length")).toUInt();
        for (quint32 i = 0; i < n; ++i) {
            QVariant item;
            if (!variantContent(v.property(i), containers + 2, &item, err)) {
                *err = QStringLiteral("[%1]: %2").arg(i).arg(*err);
                return false;
            }
            list << item;
        }
        *out = list;
        return true;
    }
    const QVariant q = v.toVariant();
    if (q.typeId() != QMetaType::QVariantMap) {
        if (!QDBusMetaType::typeToSignature(q.metaType())) {
            *err = QStringLiteral("a %1 has no D-Bus form")
                       .arg(QString::fromLatin1(q.metaType().name()));
            return false;
        }
        *out = q;
        return detail::isText(q.toStringList().join(QString()), err);
    }
    QVariantMap map;                                        // a{sv}
    QJSValueIterator it(v);
    while (it.hasNext()) {
        it.next();
        QVariant item;
        if (!detail::isText(it.name(), err)
            || !variantContent(it.value(), containers + 3, &item, err)) {
            *err = QStringLiteral("key '%1': %2").arg(it.name(), *err);
            return false;
        }
        map.insert(it.name(), item);
    }
    *out = map;
    return true;
}

// What a variant for `v` holds: the value of a QDBusVariant as its type, any other as its
// natural one. Bare, since Qt puts each element of an av or a{sv} into a variant itself.
bool variantContent(const QJSValue& v, int containers, QVariant* out, QString* err)
{
    const JsDBusVariant* typed = typedValue(v);
    if (!typed)
        return natural(v, containers, out, err);
    const QString type = typed->signature();
    if (type.isEmpty())
        return natural(typed->variant(), containers, out, err);
    QStringList types;
    if (!splitSignature(type, &types, err))
        return false;
    if (types.size() != 1) {
        *err = QStringLiteral("'%1' is not one complete D-Bus type").arg(type);
        return false;
    }
    return encodeTo(typed->variant(), type, containers, out, err);
}

} // namespace

static bool isSignature(const QString& s)
{
    qsizetype i = 0;
    while (i < s.size()) {
        const qsizetype n = completeTypeLength(s, i);
        if (!n)
            return false;
        i += n;
    }
    return s.size() <= 255;
}

bool splitSignature(const QString& sig, QStringList* types, QString* err)
{
    types->clear();
    for (qsizetype i = 0; i < sig.size();) {
        const qsizetype n = completeTypeLength(sig, i);
        if (!n) {
            *err = QStringLiteral("malformed D-Bus signature '%1' at offset %2").arg(sig).arg(i);
            return false;
        }
        if (sig[i] == u'h') {
            *err = QStringLiteral("unix fds ('h') are not supported");
            return false;
        }
        types->append(sig.mid(i, n));
        i += n;
    }
    return true;
}

bool encodeArgument(const QJSValue& v, const QString& t, QVariant* out, QString* err)
{
    return encodeTo(v, t, 0, out, err);
}

bool naturalArgument(const QJSValue& v, QVariant* out, QString* err)
{
    return natural(v, 0, out, err);
}

bool isValidMemberName(const QString& name)
{
    if (name.isEmpty() || name.size() > 255)
        return false;
    if (name[0] >= u'0' && name[0] <= u'9')
        return false;
    return std::all_of(name.cbegin(), name.cend(), detail::isNameChar);
}

bool isValidObjectPath(const QString& p)
{
    return detail::isValidObjectPath(p);
}

bool isValidInterfaceName(const QString& name)
{
    if (name.isEmpty() || name.size() > 255)
        return false;
    const auto segments = QStringView{name}.split(QLatin1Char('.'));
    if (segments.size() < 2)
        return false;
    for (const auto& seg : segments)
        if (!isValidMemberName(seg.toString()))
            return false;
    return true;
}

bool encodeArguments(const QJSValue& args, const QString& signature, QVariantList* out,
                     QString* err)
{
    const bool typed = !signature.isNull();
    QStringList types;
    if (typed && !splitSignature(signature, &types, err))
        return false;
    const quint32 n = args.isArray() ? args.property(QStringLiteral("length")).toUInt()
                    : (args.isUndefined() || args.isNull()) ? 0 : 1;
    if (typed && n != quint32(types.size())) {
        *err = QStringLiteral("%1 argument(s) for %2 type(s)").arg(n).arg(types.size());
        return false;
    }

    for (quint32 i = 0; i < n; ++i) {
        QVariant v;
        QString why;
        const QJSValue a = args.isArray() ? args.property(i) : args;
        if (typed) {
            const QString& type = types[qsizetype(i)];
            if (!encodeArgument(a, type, &v, &why)) {
                *err = QStringLiteral("argument %1 ('%2'): %3").arg(i).arg(type, why);
                return false;
            }
        } else if (!naturalArgument(a, &v, &why)) {
            *err = QStringLiteral("argument %1: %2").arg(i).arg(why);
            return false;
        }
        out->append(v);
    }
    return true;
}

// -----------------------------------------------------------------------------

bool isValidBusName(const QString& name)
{
    if (name.isEmpty() || name.size() > 255)
        return false;
    const bool unique = name.startsWith(u':');
    const auto segments = QStringView{name}.mid(unique ? 1 : 0).split(u'.');
    if (segments.size() < 2)
        return false;
    for (const auto& seg : segments) {
        if (seg.isEmpty() || (!unique && seg[0] >= u'0' && seg[0] <= u'9'))
            return false;
        for (const QChar c : seg)
            if (!detail::isNameChar(c) && c != u'-')
                return false;
    }
    return true;
}

} // namespace DbusMarshal
