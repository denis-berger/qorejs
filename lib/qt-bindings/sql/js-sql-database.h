#pragma once

#include <QJSValue>
#include <QtQmlIntegration>
#include <QObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QString>

// A QSqlError as a plain object, made in the engine of `self`.
QJSValue sqlErrorFor(const QObject* self, const QSqlError& err);

// QSqlDatabase for scripts. It holds the connection's name only and asks Qt for the connection each
// time, so that close() can remove it.
//
// As in Qt a second one under the same name takes the connection over. The first is
// then closed for good, and leaves the connection of the second alone.
//
// close() also removes the connection, unlike Qt's: the object cannot be opened again
// (plans/done/002-database.md).
class JsSqlDatabase : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SqlDatabase)

public:
    Q_INVOKABLE JsSqlDatabase();
    Q_INVOKABLE explicit JsSqlDatabase(const QString& driver);
    Q_INVOKABLE JsSqlDatabase(const QString& driver, const QString& connName);
    ~JsSqlDatabase() override;

    Q_INVOKABLE void setDatabaseName(const QString& name) { connection().setDatabaseName(name); }
    Q_INVOKABLE void setHostName(const QString& host) { connection().setHostName(host); }
    Q_INVOKABLE void setPort(int port) { connection().setPort(port); }
    Q_INVOKABLE void setUserName(const QString& user) { connection().setUserName(user); }
    Q_INVOKABLE void setPassword(const QString& pass) { connection().setPassword(pass); }
    Q_INVOKABLE void setConnectOptions(const QString& opts) { connection().setConnectOptions(opts); }

    Q_INVOKABLE QString databaseName() const { return connection().databaseName(); }
    Q_INVOKABLE QString hostName() const { return connection().hostName(); }
    Q_INVOKABLE int     port() const { return connection().port(); }
    Q_INVOKABLE QString userName() const { return connection().userName(); }
    Q_INVOKABLE QString connectOptions() const { return connection().connectOptions(); }

    Q_INVOKABLE bool open() { return connection().open(); }
    Q_INVOKABLE void close();
    Q_INVOKABLE bool isOpen() const { return connection().isOpen(); }
    Q_INVOKABLE bool isValid() const { return connection().isValid(); }

    Q_INVOKABLE bool transaction() { return connection().transaction(); }
    Q_INVOKABLE bool commit() { return connection().commit(); }
    Q_INVOKABLE bool rollback() { return connection().rollback(); }

    Q_INVOKABLE QJSValue lastError() const { return sqlErrorFor(this, connection().lastError()); }
    Q_INVOKABLE QString  driverName() const { return connection().driverName(); }
    Q_INVOKABLE QString  connectionName() const { return m_connName; }

    // An invalid one after close().
    QSqlDatabase connection() const;

private:
    void initConnection(const QString& driver, const QString& connName);

    bool ownsConnection() const;

    QString m_connName;
};
