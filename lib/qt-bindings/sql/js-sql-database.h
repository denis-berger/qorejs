#pragma once

#include <QJSValue>
#include <QtQmlIntegration>
#include <QObject>
#include <QSqlDatabase>
#include <QString>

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

    Q_INVOKABLE void setDatabaseName(const QString& name);
    Q_INVOKABLE void setHostName(const QString& host);
    Q_INVOKABLE void setPort(int port);
    Q_INVOKABLE void setUserName(const QString& user);
    Q_INVOKABLE void setPassword(const QString& pass);
    Q_INVOKABLE void setConnectOptions(const QString& opts);

    Q_INVOKABLE QString databaseName() const;
    Q_INVOKABLE QString hostName() const;
    Q_INVOKABLE int     port() const;
    Q_INVOKABLE QString userName() const;
    Q_INVOKABLE QString connectOptions() const;

    Q_INVOKABLE bool open();
    Q_INVOKABLE void close();
    Q_INVOKABLE bool isOpen() const;
    Q_INVOKABLE bool isValid() const;

    Q_INVOKABLE bool transaction();
    Q_INVOKABLE bool commit();
    Q_INVOKABLE bool rollback();

    Q_INVOKABLE QJSValue lastError() const;
    Q_INVOKABLE QString  driverName() const;
    Q_INVOKABLE QString  connectionName() const { return m_connName; }

    // An invalid one after close().
    QSqlDatabase connection() const;

private:
    void initConnection(const QString& driver, const QString& connName);

    bool ownsConnection() const;

    QString m_connName;
};
