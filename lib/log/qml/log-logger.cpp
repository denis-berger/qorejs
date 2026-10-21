#include "log-logger.h"

#include <qorelog/log-core.h>

#include <QByteArray>
#include <QHash>
#include <QJSEngine>
#include <QLatin1Char>
#include <QLoggingCategory>
#include <QMessageLogger>
#include <QMetaType>
#include <QMutex>
#include <QMutexLocker>
#include <QStringList>
#include <QVariant>
#include <QtGlobal>

Logger::Logger(QLoggingCategory* cat, QObject* parent)
    : QObject(parent), m_cat(cat) {}

Logger* Logger::forName(const QString& name)
{
    static QMutex mutex;
    static QHash<QString, Logger*> cache;
    QMutexLocker lock(&mutex);
    auto it = cache.constFind(name);
    if (it != cache.constEnd())
        return *it;
    // Process lifetime, like the category it wraps — deliberately UNPARENTED:
    // setParent() sends ChildAdded to the parent, and LogCore's origin event
    // filter sees sent events too. A host-owned parent resolves to "no
    // session", which cleared the origin of the record this very call was
    // about to emit (the first Log.get(name) from a session lost its origin).
    // CppOwnership keeps the JS engine from collecting the unparented object.
    auto* log = new Logger(&QoreLog::LogCore::instance()->category(name));
    QJSEngine::setObjectOwnership(log, QJSEngine::CppOwnership);
    cache.insert(name, log);
    return log;
}

// One printf-style emit through the category. QMessageLogger's category
// overloads (qlogging.h) take a `const QLoggingCategory&` directly, so a
// *runtime* category pointer works without the qC* macros (which expect a
// compile-time CategoryFunction). context.file/line are passed null: a JS
// logger call has no meaningful C++ source location, and V4 does not populate
// QMessageLogContext for JS frames the way it does for QML (quirk #35); the
// category name is what identifies these records.
//
// The UTF-8 bytes MUST be held in a local QByteArray that outlives the emit:
// `qPrintable(msg)` returns a pointer into a temporary QByteArray destroyed at
// the end of the expression, leaving a dangling pointer (this truncated
// Warning/Critical output to its first char in testing — Info survived by luck).
static void emitCategorized(QtMsgType type, QLoggingCategory& cat, const QString& msg)
{
    const QByteArray raw = msg.toUtf8();
    const char* const s = raw.constData();
    switch (type) {
    case QtDebugMsg:
        QMessageLogger(nullptr, 0, nullptr).debug(cat, "%s", s); break;
    case QtInfoMsg:
        QMessageLogger(nullptr, 0, nullptr).info(cat, "%s", s); break;
    case QtWarningMsg:
        QMessageLogger(nullptr, 0, nullptr).warning(cat, "%s", s); break;
    case QtCriticalMsg:
        QMessageLogger(nullptr, 0, nullptr).critical(cat, "%s", s); break;
    default:
        // QtFatalMsg (and any future type) is unreachable via the public API —
        // err() maps to Critical, the highest level a log call emits. Never
        // route a log call into fatal(), which would abort() the process; clamp
        // to Critical instead.
        QMessageLogger(nullptr, 0, nullptr).critical(cat, "%s", s); break;
    }
}

void Logger::emitAt(QtMsgType type, bool enabled, const QJSValue& a,
                    const QJSValue& b, const QJSValue& c, const QJSValue& d)
{
    if (!enabled)
        return;                 // gate BEFORE joinArgs — a callable arg stays uninvoked
    emitCategorized(type, *m_cat, joinArgs(a, b, c, d));
}

void Logger::dbg(const QJSValue& a, const QJSValue& b, const QJSValue& c, const QJSValue& d)
{ emitAt(QtDebugMsg, m_cat->isDebugEnabled(), a, b, c, d); }

void Logger::inf(const QJSValue& a, const QJSValue& b, const QJSValue& c, const QJSValue& d)
{ emitAt(QtInfoMsg, m_cat->isInfoEnabled(), a, b, c, d); }

void Logger::wrn(const QJSValue& a, const QJSValue& b, const QJSValue& c, const QJSValue& d)
{ emitAt(QtWarningMsg, m_cat->isWarningEnabled(), a, b, c, d); }

void Logger::err(const QJSValue& a, const QJSValue& b, const QJSValue& c, const QJSValue& d)
{ emitAt(QtCriticalMsg, m_cat->isCriticalEnabled(), a, b, c, d); }

// Hexdump byte cap — a runaway buffer neither fully materializes here nor
// floods the ring/output. Shared by extractBytes (limits the read) and
// formatHexdump (limits the render); the cap only bites after the level gate.
static constexpr int kHexdumpCap = 4096;

// Pull up to `cap` raw bytes out of whatever JS shape the caller passed, and
// report the TRUE byte count in `totalOut` (so formatHexdump can note how many
// were truncated). Order — cheapest/most-specific first so the expensive
// QVariant bridge only runs for an actual ArrayBuffer:
//  1. String → UTF-8 bytes.
//  2. Indexable byte sequence — a JS Array or typed array (Uint8Array, …):
//     numeric `length` + integer index 0..255. `length` IS the true total, so
//     only the first `cap` bytes are read even for a multi-MB array. The first
//     out-of-range value aborts (treats it as "not a byte sequence" rather than
//     emitting garbage). The universally-reliable path.
//  3. ArrayBuffer round-trip — qorejs hands a QByteArray back to JS as an
//     ArrayBuffer (no `length` property, so it falls here); toVariant() bridges
//     it back to a QByteArray on Qt builds where the V4↔QVariant bridge handles
//     ArrayBuffer (not all do — a caller on such a Qt should wrap
//     `new Uint8Array(buf)` to take path 2). left(cap) copies only the shown
//     prefix (QByteArray is implicitly shared, so the true total is free).
static QByteArray extractBytes(const QJSValue& v, int cap, int& totalOut)
{
    totalOut = 0;
    if (v.isUndefined() || v.isNull())
        return {};

    if (v.isString()) {
        const QByteArray utf8 = v.toString().toUtf8();
        totalOut = utf8.size();
        return utf8.left(cap);
    }

    const QJSValue lenV = v.property(QStringLiteral("length"));
    if (lenV.isNumber()) {
        const quint32 n = lenV.toUInt();
        const quint32 read = qMin(n, quint32(cap));
        QByteArray out;
        out.reserve(int(read));
        for (quint32 i = 0; i < read; ++i) {
            const int b = v.property(i).toInt();
            if (b < 0 || b > 255) {
                totalOut = out.size();   // not a byte sequence → keep what we have, stop
                return out;
            }
            out.append(char(b));
        }
        totalOut = int(n);
        return out;
    }

    const QVariant var = v.toVariant();
    if (var.userType() == QMetaType::QByteArray) {
        const QByteArray ba = var.toByteArray();
        totalOut = ba.size();
        return ba.left(cap);
    }
    return {};
}

// Canonical 16-byte/line hexdump (`hexdump -C` style): 8-hex offset, two
// 8-byte hex groups, ASCII gutter with `.` for non-printables. `data` is the
// already-capped prefix (extractBytes read at most kHexdumpCap bytes); `total`
// is the TRUE byte count, so the truncation note reports how many the cap hid.
static QString formatHexdump(const QString& label, const QByteArray& data, int total)
{
    static const char hexd[] = "0123456789abcdef";
    static constexpr int kBytesPerLine = 16;

    QString out;
    if (!label.isEmpty()) {
        out += label;
        out += u'\n';
    }

    if (total == 0) {
        out += QStringLiteral("(0 bytes)");
        return out;
    }

    const int shown = data.size();   // == qMin(total, kHexdumpCap)
    const char* const d = data.constData();

    auto appendLine = [&](int off, int len) {
        out += QString::number(off, 16).rightJustified(8, u'0');
        out += u"  ";
        for (int g = 0; g < 2; ++g) {
            for (int i = 0; i < 8; ++i) {
                const int idx = off + g * 8 + i;
                if (idx < off + len) {
                    const unsigned char c = (unsigned char)d[idx];
                    out += QLatin1Char(hexd[c >> 4]);
                    out += QLatin1Char(hexd[c & 0xf]);
                    out += u' ';
                } else {
                    out += QStringLiteral("   ");   // pad so the ASCII gutter aligns
                }
            }
            if (g == 0) out += u' ';                // extra space between the two groups
        }
        out += u'|';
        for (int i = 0; i < len; ++i) {
            const unsigned char c = (unsigned char)d[off + i];
            out += (c >= 0x20 && c < 0x7f) ? QLatin1Char(char(c)) : QLatin1Char('.');
        }
        out += u'|';
        out += u'\n';
    };

    int off = 0;
    for (; off + kBytesPerLine <= shown; off += kBytesPerLine)
        appendLine(off, kBytesPerLine);
    if (off < shown)
        appendLine(off, shown - off);

    if (total > shown)
        out += QStringLiteral("... (%1 more bytes truncated)").arg(total - shown);
    else if (!out.isEmpty() && out.back() == u'\n')
        out.chop(1);   // drop the trailing newline — the handler adds one
    return out;
}

void Logger::hexdump(const QString& label, const QJSValue& buf, const QString& level)
{
    QtMsgType type;
    bool enabled;
    const QString lv = level.isEmpty() ? QStringLiteral("dbg") : level.toLower();
    if (lv == QLatin1String("inf")) {
        type = QtInfoMsg;     enabled = m_cat->isInfoEnabled();
    } else if (lv == QLatin1String("wrn")) {
        type = QtWarningMsg;  enabled = m_cat->isWarningEnabled();
    } else if (lv == QLatin1String("err")) {
        type = QtCriticalMsg; enabled = m_cat->isCriticalEnabled();
    } else {
        type = QtDebugMsg;    enabled = m_cat->isDebugEnabled();   // "dbg" + unknown → debug
    }
    if (!enabled)
        return;   // gate BEFORE extract/format — the buffer is never read when gated off
    int total = 0;
    const QByteArray bytes = extractBytes(buf, kHexdumpCap, total);
    emitCategorized(type, *m_cat, formatHexdump(label, bytes, total));
}

QString Logger::joinArgs(const QJSValue& a, const QJSValue& b,
                         const QJSValue& c, const QJSValue& d)
{
    // Lazy form: first arg callable → invoke only on a passed gate, its return
    // is the message (string, or array of parts joined space-separated).
    if (a.isCallable()) {
        const QJSValue ret = a.call();
        if (ret.isArray()) {
            QStringList parts;
            const quint32 n = ret.property(QStringLiteral("length")).toUInt();
            for (quint32 i = 0; i < n; ++i)
                parts << ret.property(i).toString();
            return parts.join(u' ');
        }
        return ret.toString();
    }

    // Eager form: join the leading args, stopping at the first undefined. The
    // trailing defaults are default-constructed QJSValues (undefined) and are
    // indistinguishable from an explicitly-passed `undefined`, so we take the
    // leading defined run as the argument list. (An interior explicit
    // `undefined` therefore truncates the rest — inf("a", undefined, "c") →
    // "a" — which is predictable, unlike the old "skip every hole" that
    // silently spliced "a c".)
    QStringList parts;
    for (const QJSValue& v : {a, b, c, d}) {
        if (v.isUndefined())
            break;
        parts << v.toString();
    }
    return parts.join(u' ');
}
