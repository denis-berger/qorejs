#include "js-sql-query.h"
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

// -----------------------------------------------------------------------------

JsSqlQuery::JsSqlQuery(JsSqlDatabase* db)
{
    // V4 cannot reliably throw from constructors (the QObject has no engine
    // yet). If `db` is null (caller passed an incompatible argument), leave
    // the underlying QSqlQuery default-constructed — all operations will
    // fail and lastError() will report it.
    if (!db)
        return;
    setParent(db);
    m_query = QSqlQuery(QSqlDatabase::database(db->internalConnName(), false));
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::exec()
{
    return m_query.exec();
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::exec(const QString& sql)
{
    return m_query.exec(sql);
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::prepare(const QString& sql)
{
    return m_query.prepare(sql);
}

// -----------------------------------------------------------------------------

void JsSqlQuery::bindValue(const QJSValue& placeholder, const QJSValue& value)
{
    QVariant v = jsToVariant(value);
    if (placeholder.isNumber()) {
        m_query.bindValue(placeholder.toInt(), v);
    } else {
        QString name = placeholder.toString();
        // Qt accepts ":name" form; users may pass "name" or ":name" — pass through.
        m_query.bindValue(name, v);
    }
}

// -----------------------------------------------------------------------------

void JsSqlQuery::addBindValue(const QJSValue& valueOrArray)
{
    if (valueOrArray.isArray()) {
        QVariantList list;
        const int n = valueOrArray.property("length").toInt();
        list.reserve(n);
        for (int i = 0; i < n; ++i)
            list.append(jsToVariant(valueOrArray.property(i)));
        m_query.addBindValue(list);
    } else {
        m_query.addBindValue(jsToVariant(valueOrArray));
    }
}

// -----------------------------------------------------------------------------

bool JsSqlQuery::execBatch()
{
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

QVariant JsSqlQuery::jsToVariant(const QJSValue& v)
{
    if (v.isNull() || v.isUndefined())
        return QVariant();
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
