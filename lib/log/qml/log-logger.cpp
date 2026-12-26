#include "log-logger.h"

#include <qorelog/log-core.h>

#include <QByteArray>
#include <QDebug>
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

const QJSValue& Logger::omitted()
{
    static const QJSValue nothing;
    return nothing;
}

Logger* Logger::forName(const QString& name)
{
    static QMutex mutex;
    static QHash<QString, Logger*> cache;
    QMutexLocker lock(&mutex);
    auto it = cache.constFind(name);
    if (it != cache.constEnd())
        return *it;
    // Unparented on purpose: setParent() sends ChildAdded, the origin filter
    // sees it as a host delivery and clears the origin of the record about to
    // be emitted.
    auto* log = new Logger(&QoreLog::LogCore::instance()->category(name));
    QJSEngine::setObjectOwnership(log, QJSEngine::CppOwnership);
    cache.insert(name, log);
    return log;
}

// As a stream: with a format, the text would end at a NUL character.
static void emitCategorized(QtMsgType type, QLoggingCategory& cat, const QString& msg)
{
    const QMessageLogger logger(nullptr, 0, nullptr);
    switch (type) {
    case QtDebugMsg:    logger.debug(cat).noquote().nospace() << msg; break;
    case QtInfoMsg:     logger.info(cat).noquote().nospace() << msg; break;
    case QtWarningMsg:  logger.warning(cat).noquote().nospace() << msg; break;
    // Never fatal(): it aborts.
    default:            logger.critical(cat).noquote().nospace() << msg; break;
    }
}

void Logger::emitAt(QtMsgType type, bool enabled, const QJSValue& a,
                    const QJSValue& b, const QJSValue& c, const QJSValue& d)
{
    if (!enabled)
        return;                 // before joinArgs: a lazy arg stays uncalled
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

static constexpr int kHexdumpCap = 4096;

// First `cap` bytes; `totalOut` = full size, -1 for what has no bytes. Tries string, then
// anything with a numeric `length` (Array, typed array; stops at a non-byte), then an
// ArrayBuffer via toVariant() — which not every Qt build bridges (wrap it in a
// Uint8Array there).
static QByteArray extractBytes(const QJSValue& v, int cap, int& totalOut)
{
    totalOut = -1;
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
            if (b < -128 || b > 255) {       // an Int8Array has negative ones
                totalOut = out.size();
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

// `hexdump -C` layout. `data` is the capped prefix of `total` bytes.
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

    const int shown = data.size();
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
                    out += QStringLiteral("   ");
                }
            }
            if (g == 0) out += u' ';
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
        out.chop(1);
    return out;
}

void Logger::hexdump(const QJSValue& label, const QJSValue& buf, const QString& level)
{
    const QtMsgType type = level.isEmpty() ? QtDebugMsg
                                           : QoreLog::logTypeFromLabel(level, QtFatalMsg);
    if (type == QtFatalMsg) {      // which is no name of a level
        QoreLog::LogCore::misuse(this, QStringLiteral("hexdump: unknown level '%1' (dbg, inf, "
                                                      "wrn or err)").arg(level));
        return;
    }
    if (!m_cat->isEnabled(type))
        return;
    int total = 0;
    const QByteArray bytes = extractBytes(buf, kHexdumpCap, total);
    const QString text = label.isNull() || label.isUndefined() ? QString() : label.toString();
    if (total < 0)
        emitCategorized(type, *m_cat, QStringLiteral("%1(no bytes: %2)")
                                          .arg(text.isEmpty() ? text : text + u'\n', buf.toString()));
    else
        emitCategorized(type, *m_cat, formatHexdump(text, bytes, total));
}

QString Logger::joinArgs(const QJSValue& a, const QJSValue& b,
                         const QJSValue& c, const QJSValue& d)
{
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

    QStringList parts;
    for (const QJSValue* v : {&a, &b, &c, &d}) {
        if (v == &omitted())
            break;
        parts << v->toString();
    }
    return parts.join(u' ');
}
