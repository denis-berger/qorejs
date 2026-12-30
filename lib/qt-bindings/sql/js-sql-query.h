#pragma once

#include <QJSValue>
#include <QtQmlIntegration>
#include <QObject>
#include <QSqlQuery>
#include <QString>
#include <QVariant>

#include <optional>

#include "js-sql-database.h"

// QSqlQuery for scripts. Keeps its database, which a script may have dropped,
// for as long as it lives; it goes itself when the script drops it, and with it the lock
// an unfinished SELECT holds. After db.close() exec() fails.
class JsSqlQuery : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SqlQuery)
    QML_UNCREATABLE("SqlQuery is created via new QSqlQuery(db) in JS")

public:
    Q_INVOKABLE explicit JsSqlQuery(JsSqlDatabase* db);

    Q_INVOKABLE bool exec();
    Q_INVOKABLE bool exec(const QString& sql);
    Q_INVOKABLE bool prepare(const QString& sql);
    // A value is null, a boolean, a number, a string, a Date or bytes; anything else
    // throws a TypeError. A placeholder is its index or its name, with or without the
    // colon; one the prepared statement does not have throws too.
    Q_INVOKABLE void bindValue(const QJSValue& placeholder, const QJSValue& value);
    // An array holds one value per row, for execBatch().
    Q_INVOKABLE void addBindValue(const QJSValue& valueOrArray);
    Q_INVOKABLE bool execBatch();

    Q_INVOKABLE bool next() { return m_query.next(); }
    Q_INVOKABLE bool previous() { return m_query.previous(); }
    Q_INVOKABLE bool first() { return m_query.first(); }
    Q_INVOKABLE bool last() { return m_query.last(); }
    Q_INVOKABLE bool seek(int index) { return m_query.seek(index); }
    Q_INVOKABLE bool isValid() const { return m_query.isValid(); }
    Q_INVOKABLE bool isSelect() const { return m_query.isSelect(); }
    Q_INVOKABLE bool isActive() const { return m_query.isActive(); }
    Q_INVOKABLE int  at() const { return m_query.at(); }

    Q_INVOKABLE QJSValue value(const QJSValue& indexOrName) const;
    Q_INVOKABLE QJSValue record() const;

    Q_INVOKABLE int      size() const { return m_query.size(); }
    Q_INVOKABLE int      numRowsAffected() const { return m_query.numRowsAffected(); }
    Q_INVOKABLE QJSValue lastInsertId() const { return variantToJs(m_query.lastInsertId()); }
    Q_INVOKABLE QString  executedQuery() const { return m_query.executedQuery(); }

    Q_INVOKABLE QJSValue lastError() const { return sqlErrorFor(this, m_query.lastError()); }

    Q_INVOKABLE void finish() { m_query.finish(); }
    Q_INVOKABLE void clear() { m_query.clear(); }

private:
    QJSValue variantToJs(const QVariant& v) const;
    std::optional<QVariant> jsToVariant(const QJSValue& v) const;

    QJSValue  m_database;       // the script's value of it
    QSqlQuery m_query;
    bool      m_prepared = false;
};
