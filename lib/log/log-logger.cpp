#include "log-logger.h"

#include <QLoggingCategory>
#include <QMessageLogger>
#include <QStringList>
#include <QtGlobal>

Logger::Logger(QLoggingCategory* cat, QObject* parent)
    : QObject(parent), m_cat(cat) {}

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
