#pragma once

#include <QJSValue>
#include <QtQmlIntegration>
#include <QObject>
#include <QSqlQuery>
#include <QString>
#include <QVariant>

#include <optional>

class JsSqlDatabase;

// JS-facing wrapper for QSqlQuery. Keeps its database, which a script may have dropped,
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

    Q_INVOKABLE bool next();
    Q_INVOKABLE bool previous();
    Q_INVOKABLE bool first();
    Q_INVOKABLE bool last();
    Q_INVOKABLE bool seek(int index);
    Q_INVOKABLE bool isValid() const;
    Q_INVOKABLE bool isSelect() const;
    Q_INVOKABLE bool isActive() const;
    Q_INVOKABLE int  at() const;

    Q_INVOKABLE QJSValue value(const QJSValue& indexOrName) const;
    Q_INVOKABLE QJSValue record() const;

    Q_INVOKABLE int      size() const;
    Q_INVOKABLE int      numRowsAffected() const;
    Q_INVOKABLE QJSValue lastInsertId() const;
    Q_INVOKABLE QString  executedQuery() const;

    Q_INVOKABLE QJSValue lastError() const;

    Q_INVOKABLE void finish();
    Q_INVOKABLE void clear();

private:
    QJSValue variantToJs(const QVariant& v) const;
    std::optional<QVariant> jsToVariant(const QJSValue& v) const;

    QJSValue  m_database;       // the script's value of it
    QSqlQuery m_query;
    bool      m_prepared = false;
};
