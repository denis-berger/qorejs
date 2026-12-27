#include "bluez-util.h"

#include <QJSValue>
#include <QRegularExpression>
#include <QVariantList>
#include <QVariantMap>

namespace BluezUtil {

bool toBytes(const QVariant& in, StringBytes strings, QByteArray* out, QString* err)
{
    QVariant v = in;
    if (v.metaType() == QMetaType::fromType<QJSValue>())
        v = v.value<QJSValue>().toVariant();
    if (v.metaType() == QMetaType::fromType<QByteArray>()) {
        *out = v.toByteArray();
        return true;
    }
    if (v.metaType() == QMetaType::fromType<QString>()) {
        if (strings == StringBytes::Utf8) {
            *out = v.toString().toUtf8();
            return true;
        }
        QString hex = v.toString();
        if (hex.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
            hex = hex.mid(2);
        static const QRegularExpression re(QStringLiteral("^([0-9A-Fa-f]{2})*$"));
        if (!re.match(hex).hasMatch()) {
            *err = QStringLiteral("hex string expected, got \"%1\"").arg(v.toString());
            return false;
        }
        *out = QByteArray::fromHex(hex.toLatin1());
        return true;
    }
    const QString expected = strings == StringBytes::Hex
        ? QStringLiteral("expected an ArrayBuffer, a typed array, an array of byte values "
                         "or a hex string")
        : QStringLiteral("expected an ArrayBuffer, a typed array, an array of byte values "
                         "or a string");
    if (v.metaType() == QMetaType::fromType<QVariantMap>()) {
        // A typed array nested in a QVariantMap arrives as { "0": b0, "1": b1, ... }.
        const QVariantMap m = v.toMap();
        QVariantList list;
        for (int i = 0; i < m.size(); ++i) {
            const auto it = m.constFind(QString::number(i));
            if (it == m.cend()) {
                *err = expected;
                return false;
            }
            list.append(*it);
        }
        v = list;
    }
    if (v.canConvert<QVariantList>()) {
        out->clear();
        for (const QVariant& b : v.toList()) {
            bool ok = false;
            const int n = b.toInt(&ok);
            if (!ok || n < 0 || n > 255 || b.toDouble() != n) {
                *err = QStringLiteral("byte value 0..255 expected, got %1").arg(b.toString());
                return false;
            }
            out->append(char(n));
        }
        return true;
    }
    *err = expected;
    return false;
}

QString fullUuid(const QString& uuid)
{
    QString s = uuid.toLower();
    s.remove(QLatin1Char('{')).remove(QLatin1Char('}'));
    if (s.startsWith(QLatin1String("0x")))
        s = s.mid(2);
    static const QRegularExpression hex4(QStringLiteral("^[0-9a-f]{4}$"));
    static const QRegularExpression hex8(QStringLiteral("^[0-9a-f]{8}$"));
    static const QRegularExpression full(QStringLiteral(
        "^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$"));
    if (hex4.match(s).hasMatch())
        s = QStringLiteral("0000") + s;
    if (hex8.match(s).hasMatch())
        s += QStringLiteral("-0000-1000-8000-00805f9b34fb");
    return full.match(s).hasMatch() ? s : QString();
}

QString addressOf(const QString& devicePath)
{
    static const QRegularExpression re(QStringLiteral("/dev_([0-9A-Fa-f_]{17})$"));
    const auto m = re.match(devicePath);
    return m.hasMatch() ? m.captured(1).replace(QLatin1Char('_'), QLatin1Char(':')) : QString();
}

QDBusConnection busFor(const QString& name)
{
    return name == QLatin1String("session") ? QDBusConnection::sessionBus()
                                            : QDBusConnection::systemBus();
}

void answer(const QDBusConnection& conn, const QDBusMessage& call, const QVariantList& values)
{
    if (call.isReplyRequired())
        conn.send(call.createReply(values));
}

void refuse(const QDBusConnection& conn, const QDBusMessage& call, const QString& errName,
            const QString& text)
{
    if (call.isReplyRequired())
        conn.send(call.createErrorReply(errName, text));
}

} // namespace BluezUtil
