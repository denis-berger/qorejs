#include "dbus-marshal.h"

#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QDBusSignature>
#include <QDBusVariant>
#include <QJSEngine>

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

    // Complex type: recurse through convertDbusArgument.
    return convertDbusArgument(engine, arg);
}

QJSValue convertVariant(QJSEngine* engine, const QVariant& v)
{
    // Complex D-Bus types (arrays, dicts, structs) arrive as QDBusArgument.
    if (v.metaType() == QMetaType::fromType<QDBusArgument>())
        return convertDbusArgument(engine, v.value<QDBusArgument>());

    switch (v.typeId()) {
    case QMetaType::Bool:         return engine->toScriptValue(v.toBool());
    case QMetaType::Int:          return engine->toScriptValue(v.toInt());
    case QMetaType::UInt:         return engine->toScriptValue(v.toUInt());
    case QMetaType::LongLong:     return engine->toScriptValue(v.toLongLong());
    case QMetaType::ULongLong:    return engine->toScriptValue(v.toULongLong());
    case QMetaType::Double:       return engine->toScriptValue(v.toDouble());
    case QMetaType::QString:      return engine->toScriptValue(v.toString());
    case QMetaType::QByteArray:   return engine->toScriptValue(v.toByteArray());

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
            if (!(c.isLetterOrNumber() || c == QLatin1Char('_')))
                return false;
    }
    return true;
}

// Extract an integral double in [min, max]; never rounds.
template <typename T>
bool integralNumber(const QJSValue& v, double min, double max,
                    QVariant* out, QString* err, const char* code)
{
    if (!v.isNumber()) {
        *err = QStringLiteral("expected a number for D-Bus type '%1'").arg(QChar::fromLatin1(code[0]));
        return false;
    }
    const double d = v.toNumber();
    if (std::isnan(d) || std::isinf(d) || std::trunc(d) != d || d < min || d > max) {
        *err = QStringLiteral("%1 is not an integral value in [%2, %3] for D-Bus type '%4'")
                   .arg(d).arg(min).arg(max).arg(QChar::fromLatin1(code[0]));
        return false;
    }
    *out = QVariant(static_cast<T>(d));
    return true;
}

} // namespace detail

// -----------------------------------------------------------------------------

QJSValue convertVariant(QJSEngine* engine, const QVariant& v)
{
    return detail::convertVariant(engine, v);
}

bool jsValueToArgument(const QJSValue& v, QChar dbusType,
                       QVariant* out, QString* err)
{
    const char t = dbusType.toLatin1();
    switch (t) {
    case 'b':
        *out = QVariant(v.toBool());
        return true;
    case 'y': return detail::integralNumber<uchar  >(v,    0,    255, out, err, "y");
    case 'n': return detail::integralNumber<short  >(v, -32768,  32767, out, err, "n");
    case 'q': return detail::integralNumber<ushort >(v,    0,  65535, out, err, "q");
    case 'i': return detail::integralNumber<int    >(v, INT_MIN, INT_MAX, out, err, "i");
    case 'u': return detail::integralNumber<uint   >(v,    0, UINT_MAX, out, err, "u");
    case 'x': return detail::integralNumber<qlonglong >(v, double(std::numeric_limits<qlonglong>::min()),
                                                   double(std::numeric_limits<qlonglong>::max()),
                                                   out, err, "x");
    case 't': return detail::integralNumber<qulonglong>(v, 0, double(std::numeric_limits<qulonglong>::max()),
                                                   out, err, "t");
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
        return true;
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
        QString whyNot;
        if (!isSupportedSignature(v.toString(), &whyNot)) {
            *err = QStringLiteral("'%1' is not a supported D-Bus signature: %2")
                       .arg(v.toString(), whyNot);
            return false;
        }
        *out = QVariant::fromValue(QDBusSignature(v.toString()));
        return true;
    }
    case 'v': {
        // v1: guess the inner type from the JS value (string/bool/number).
        if (v.isString())  { *out = QVariant::fromValue(QDBusVariant(v.toString())); return true; }
        if (v.isBool())    { *out = QVariant::fromValue(QDBusVariant(v.toBool()));   return true; }
        if (v.isNumber())  { *out = QVariant::fromValue(QDBusVariant(v.toNumber())); return true; }
        *err = QStringLiteral(
                   "D-Bus type 'v': only string/bool/number variant payloads are supported");
        return false;
    }
    default:
        *err = QStringLiteral("unsupported D-Bus type code '%1'").arg(dbusType);
        return false;
    }
}

bool isSupportedSignature(const QString& sig, QString* whyNot)
{
    for (const QChar c : sig) {
        const char t = c.toLatin1();
        switch (t) {
        case 'b': case 'y': case 'n': case 'q': case 'i': case 'u':
        case 'x': case 't': case 'd': case 's': case 'o': case 'g': case 'v':
            continue;
        case 'a':
            if (whyNot) *whyNot = QStringLiteral("arrays ('a') are not supported yet");
            return false;
        case '(':
            if (whyNot) *whyNot = QStringLiteral("structs ('(') are not supported yet");
            return false;
        case '{':
            if (whyNot) *whyNot = QStringLiteral("dict entries ('{') are not supported yet");
            return false;
        case 'h':
            if (whyNot) *whyNot = QStringLiteral("unix fds ('h') are not supported");
            return false;
        default:
            if (whyNot)
                *whyNot = QStringLiteral("'%1' is not a D-Bus type code").arg(c);
            return false;
        }
    }
    return true;
}

bool isValidMemberName(const QString& name)
{
    if (name.isEmpty() || name.size() > 255)
        return false;
    const QChar first = name[0];
    if (!(first.isLetter() || first == QLatin1Char('_')))
        return false;
    for (const QChar c : name)
        if (!(c.isLetterOrNumber() || c == QLatin1Char('_')))
            return false;
    return true;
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

} // namespace DbusMarshal
