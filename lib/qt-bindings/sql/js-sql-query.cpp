#include "js-sql-query.h"
#include "js-args.h"
#include "js-sql-database.h"

#include <QDate>
#include <QDateTime>
#include <QJSEngine>
#include <QMetaType>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlField>
#include <QSqlRecord>
#include <QTime>
#include <QTimeZone>
#include <QVariantList>

#include <cmath>

// -----------------------------------------------------------------------------

JsSqlQuery::JsSqlQuery(JsSqlDatabase* db)
{
    // V4 cannot reliably throw from constructors (the QObject has no engine
    // yet). If `db` is null (caller passed an incompatible argument), leave
    // the underlying QSqlQuery default-constructed — all operations will
    // fail and lastError() will report it.
    if (!db)
        return;
    if (QJSEngine* engine = qjsEngine(db))
        m_database = engine->toScriptValue<QObject*>(db);
    m_query = QSqlQuery(db->connection());
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::exec()
{
    const QVariantList bound = m_query.boundValues();
    for (const QVariant& value : bound) {
        if (value.typeId() == QMetaType::QVariantList) {
            throwFor(this, QJSValue::TypeError,
                     QStringLiteral("an array is bound, which is for execBatch()"));
            return false;
        }
    }
    return m_query.exec();
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::exec(const QString& sql)
{
    m_prepared = false;
    return m_query.exec(sql);
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::prepare(const QString& sql)
{
    m_prepared = m_query.prepare(sql);
    return m_prepared;
}

// -----------------------------------------------------------------------------

void JsSqlQuery::bindValue(const QJSValue& placeholder, const QJSValue& value)
{
    const auto v = jsToVariant(value);
    if (!v)
        return;
    if (placeholder.isNumber()) {
        // Qt makes room for as many values as the index says.
        constexpr int kMost = 65535;
        const double index = placeholder.toNumber();
        if (!(index >= 0 && index < kMost)) {
            throwFor(this, QJSValue::RangeError,
                     QStringLiteral("placeholder index out of range: %1").arg(index));
            return;
        }
        m_query.bindValue(int(index), *v);
        return;
    }
    QString name = placeholder.toString();
    if (!name.startsWith(u':'))
        name.prepend(u':');
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    // Qt drops the value. After a failed prepare() it is for exec() to tell.
    if (m_prepared && !m_query.boundValueNames().contains(name)) {
        throwFor(this, QJSValue::TypeError,
                 QStringLiteral("the statement has no placeholder %1").arg(name));
        return;
    }
#endif
    m_query.bindValue(name, *v);
}

// -----------------------------------------------------------------------------

void JsSqlQuery::addBindValue(const QJSValue& valueOrArray)
{
    if (valueOrArray.isArray()) {
        QVariantList list;
        const int n = valueOrArray.property("length").toInt();
        list.reserve(n);
        for (int i = 0; i < n; ++i) {
            const auto v = jsToVariant(valueOrArray.property(i));
            if (!v)
                return;
            list.append(*v);
        }
        m_query.addBindValue(list);
    } else if (const auto v = jsToVariant(valueOrArray)) {
        m_query.addBindValue(*v);
    }
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::execBatch()
{
    // Qt goes through the rows of the first and reads the others unchecked.
    const QVariantList bound = m_query.boundValues();
    for (const QVariant& value : bound) {
        if (value.typeId() != QMetaType::QVariantList
            || value.toList().size() != bound.first().toList().size()) {
            throwFor(this, QJSValue::TypeError,
                     QStringLiteral("execBatch() needs an array for every placeholder, all "
                                    "of the same length"));
            return false;
        }
    }
    return m_query.execBatch();
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::next()
{
    return m_query.next();
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::previous()
{
    return m_query.previous();
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::first()
{
    return m_query.first();
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::last()
{
    return m_query.last();
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::seek(int index)
{
    return m_query.seek(index);
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::isValid() const
{
    return m_query.isValid();
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::isSelect() const
{
    return m_query.isSelect();
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::isActive() const
{
    return m_query.isActive();
}

// -----------------------------------------------------------------------------

int JsSqlQuery::at() const
{
    return m_query.at();
}

// -----------------------------------------------------------------------------

QJSValue JsSqlQuery::value(const QJSValue& indexOrName) const
{
    if (!m_query.isValid())
        return QJSValue(QJSValue::UndefinedValue);
    QVariant v = indexOrName.isNumber()
        ? m_query.value(indexOrName.toInt())
        : m_query.value(indexOrName.toString());
    return variantToJs(v);
}

// -----------------------------------------------------------------------------

QJSValue JsSqlQuery::record() const
{
    QJSEngine* eng = qjsEngine(this);
    if (!eng)
        return QJSValue();
    QJSValue obj = eng->newObject();
    QSqlRecord rec = m_query.record();
    const bool haveRow = m_query.isValid();
    for (int i = 0; i < rec.count(); ++i) {
        QVariant v = haveRow ? m_query.value(i) : QVariant();
        obj.setProperty(rec.fieldName(i), variantToJs(v));
    }
    return obj;
}

// -----------------------------------------------------------------------------

int JsSqlQuery::size() const
{
    return m_query.size();
}

// -----------------------------------------------------------------------------

int JsSqlQuery::numRowsAffected() const
{
    return m_query.numRowsAffected();
}

// -----------------------------------------------------------------------------

QJSValue JsSqlQuery::lastInsertId() const
{
    return variantToJs(m_query.lastInsertId());
}

// -----------------------------------------------------------------------------

QString JsSqlQuery::executedQuery() const
{
    return m_query.executedQuery();
}

// -----------------------------------------------------------------------------

QJSValue JsSqlQuery::lastError() const
{
    QJSEngine* eng = qjsEngine(this);
    if (!eng)
        return QJSValue();
    QSqlError err = m_query.lastError();
    QJSValue obj = eng->newObject();
    obj.setProperty("type",         int(err.type()));
    obj.setProperty("text",         err.text());
    obj.setProperty("driverText",   err.driverText());
    obj.setProperty("databaseText", err.databaseText());
    obj.setProperty("nativeCode",   err.nativeErrorCode());
    obj.setProperty("isValid",      err.isValid());
    return obj;
}

// -----------------------------------------------------------------------------

void JsSqlQuery::finish()
{
    m_query.finish();
}

// -----------------------------------------------------------------------------

void JsSqlQuery::clear()
{
    m_query.clear();
}

// -----------------------------------------------------------------------------

std::optional<QVariant> JsSqlQuery::jsToVariant(const QJSValue& v) const
{
    if (v.isNull() || v.isUndefined())
        return QVariant();
    if (v.isDate())
        return v.toDateTime();
    if (v.isObject()) {
        if (const auto bytes = bytesOf(v))
            return *bytes;
        throwFor(this, QJSValue::TypeError,
                 QStringLiteral("cannot bind %1: expected null, a boolean, a number, a "
                                "string, a Date or bytes")
                     .arg(v.isArray() ? QStringLiteral("an array") : v.toString()));
        return std::nullopt;
    }
    if (v.isString()) {
        // JSON.parse() makes a "" that is a null QString, and Qt stores that as NULL.
        const QString text = v.toString();
        return text.isNull() ? QStringLiteral("") : text;
    }
    if (v.isNumber()) {
        // V4 has an int for small whole numbers only; the rest would be stored as REAL.
        constexpr double kExact = 9007199254740992.0;       // 2^53
        const double number = v.toNumber();
        if (std::abs(number) <= kExact && number == std::floor(number))
            return qint64(number);
    }
    return v.toVariant();
}

// -----------------------------------------------------------------------------

QJSValue JsSqlQuery::variantToJs(const QVariant& v) const
{
    QJSEngine* eng = qjsEngine(this);
    if (!eng)
        return QJSValue();
    if (!v.isValid() || v.isNull())
        return QJSValue(QJSValue::NullValue);
    switch (v.typeId()) {
    case QMetaType::QByteArray:
        return eng->toScriptValue(toScript(v.toByteArray()));

    case QMetaType::QDateTime: {
        qint64 ms = v.toDateTime().toMSecsSinceEpoch();
        return eng->evaluate(QStringLiteral("new Date(%1)").arg(ms));
    }

    case QMetaType::QDate: {
        QDateTime dt(v.toDate().startOfDay(QTimeZone::UTC));
        qint64 ms = dt.toMSecsSinceEpoch();
        return eng->evaluate(QStringLiteral("new Date(%1)").arg(ms));
    }

    case QMetaType::QTime: {
        QDateTime dt(QDate(1970, 1, 1), v.toTime(), QTimeZone::UTC);
        qint64 ms = dt.toMSecsSinceEpoch();
        return eng->evaluate(QStringLiteral("new Date(%1)").arg(ms));
    }

    default:
        return eng->toScriptValue(v);
    }
}
