#pragma once

#include <QJSValue>
#include <QtQmlIntegration>
#include <QObject>
#include <QSqlQuery>
#include <QString>
#include <QVariant>

class JsSqlDatabase;

// JS-facing wrapper for QSqlQuery. Parented to its JsSqlDatabase so Qt
// destroys the query before the parent database (see plans/done/002-database.md §3).
class JsSqlQuery : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SqlQuery)
    QML_UNCREATABLE("SqlQuery is created via new QSqlQuery(db) in JS")

public:
    Q_INVOKABLE explicit JsSqlQuery(JsSqlDatabase* db);

    Q_INVOKABLE bool exec();
    Q_INVOKABLE bool exec(const QString& sql);
    Q_INVOKABLE bool prepare(const QString& sql);
    Q_INVOKABLE void bindValue(const QJSValue& placeholder, const QJSValue& value);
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
    static QVariant jsToVariant(const QJSValue& v);

    QSqlQuery m_query;
};
