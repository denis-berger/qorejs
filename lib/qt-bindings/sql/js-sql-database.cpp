#include "js-sql-database.h"

#include <QHash>
#include <QJSEngine>
#include <QMutex>
#include <QSqlError>
#include <atomic>

// -----------------------------------------------------------------------------

static std::atomic<int> s_connCounter{0};

// Which wrapper a connection belongs to. Connection names are known to the whole
// process, also to other threads.
static QMutex s_ownersMutex;
static QHash<QString, const JsSqlDatabase*> s_owners;

// -----------------------------------------------------------------------------

static QString makeUniqueName()
{
    return QStringLiteral("qorejs_conn_%1").arg(s_connCounter.fetch_add(1));
}

// -----------------------------------------------------------------------------

JsSqlDatabase::JsSqlDatabase()
{
    initConnection(QStringLiteral("QSQLITE"), makeUniqueName());
}

// -----------------------------------------------------------------------------

JsSqlDatabase::JsSqlDatabase(const QString& driver)
{
    initConnection(driver, makeUniqueName());
}

// -----------------------------------------------------------------------------

JsSqlDatabase::JsSqlDatabase(const QString& driver, const QString& connName)
{
    initConnection(driver, connName);
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::initConnection(const QString& driver, const QString& connName)
{
    m_connName = connName;
    QMutexLocker lock(&s_ownersMutex);
    // Replaces an existing connection with the same name, as Qt does.
    s_owners.insert(connName, this);
    QSqlDatabase::addDatabase(driver, m_connName);
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::ownsConnection() const
{
    QMutexLocker lock(&s_ownersMutex);
    return s_owners.value(m_connName) == this;
}

// -----------------------------------------------------------------------------

QSqlDatabase JsSqlDatabase::connection() const
{
    return ownsConnection() ? QSqlDatabase::database(m_connName, /*open=*/false)
                            : QSqlDatabase();
}

// -----------------------------------------------------------------------------

JsSqlDatabase::~JsSqlDatabase()
{
    close();
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::setDatabaseName(const QString& name)
{
    connection().setDatabaseName(name);
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::setHostName(const QString& host)
{
    connection().setHostName(host);
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::setPort(int port)
{
    connection().setPort(port);
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::setUserName(const QString& user)
{
    connection().setUserName(user);
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::setPassword(const QString& pass)
{
    connection().setPassword(pass);
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::setConnectOptions(const QString& opts)
{
    connection().setConnectOptions(opts);
}

// -----------------------------------------------------------------------------

QString JsSqlDatabase::databaseName() const
{
    return connection().databaseName();
}

// -----------------------------------------------------------------------------

QString JsSqlDatabase::hostName() const
{
    return connection().hostName();
}

// -----------------------------------------------------------------------------

int JsSqlDatabase::port() const
{
    return connection().port();
}

// -----------------------------------------------------------------------------

QString JsSqlDatabase::userName() const
{
    return connection().userName();
}

// -----------------------------------------------------------------------------

QString JsSqlDatabase::connectOptions() const
{
    return connection().connectOptions();
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::open()
{
    return connection().open();
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::close()
{
    if (!ownsConnection())
        return;
    connection().close();
    QMutexLocker lock(&s_ownersMutex);
    QSqlDatabase::removeDatabase(m_connName);
    s_owners.remove(m_connName);
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::isOpen() const
{
    return connection().isOpen();
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::isValid() const
{
    return connection().isValid();
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::transaction()
{
    return connection().transaction();
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::commit()
{
    return connection().commit();
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::rollback()
{
    return connection().rollback();
}

// -----------------------------------------------------------------------------

QJSValue JsSqlDatabase::lastError() const
{
    QJSEngine* eng = qjsEngine(this);
    if (!eng)
        return QJSValue();
    QSqlError err = connection().lastError();
    QJSValue obj = eng->newObject();
    obj.setProperty("type",       int(err.type()));
    obj.setProperty("text",       err.text());
    obj.setProperty("driverText", err.driverText());
    obj.setProperty("databaseText", err.databaseText());
    obj.setProperty("nativeCode", err.nativeErrorCode());
    obj.setProperty("isValid",    err.isValid());
    return obj;
}

// -----------------------------------------------------------------------------

QString JsSqlDatabase::driverName() const
{
    return connection().driverName();
}
