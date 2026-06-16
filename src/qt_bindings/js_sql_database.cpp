#include "js_sql_database.h"

#include <QJSEngine>
#include <QSqlDatabase>
#include <QSqlError>
#include <atomic>

// -----------------------------------------------------------------------------

static std::atomic<int> s_connCounter{0};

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
    // addDatabase silently replaces an existing connection with the same name.
    // We don't try to detect that here — it matches Qt's behaviour and is
    // useful for explicit-name reuse.
    QSqlDatabase::addDatabase(driver, m_connName);
}

// -----------------------------------------------------------------------------

JsSqlDatabase::~JsSqlDatabase()
{
    if (!m_closed && QSqlDatabase::contains(m_connName)) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_connName, /*open=*/false);
            if (db.isOpen())
                db.close();
        }
        QSqlDatabase::removeDatabase(m_connName);
    }
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::setDatabaseName(const QString& name)
{
    QSqlDatabase::database(m_connName, false).setDatabaseName(name);
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::setHostName(const QString& host)
{
    QSqlDatabase::database(m_connName, false).setHostName(host);
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::setPort(int port)
{
    QSqlDatabase::database(m_connName, false).setPort(port);
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::setUserName(const QString& user)
{
    QSqlDatabase::database(m_connName, false).setUserName(user);
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::setPassword(const QString& pass)
{
    QSqlDatabase::database(m_connName, false).setPassword(pass);
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::setConnectOptions(const QString& opts)
{
    QSqlDatabase::database(m_connName, false).setConnectOptions(opts);
}

// -----------------------------------------------------------------------------

QString JsSqlDatabase::databaseName() const
{
    return QSqlDatabase::database(m_connName, false).databaseName();
}

// -----------------------------------------------------------------------------

QString JsSqlDatabase::hostName() const
{
    return QSqlDatabase::database(m_connName, false).hostName();
}

// -----------------------------------------------------------------------------

int JsSqlDatabase::port() const
{
    return QSqlDatabase::database(m_connName, false).port();
}

// -----------------------------------------------------------------------------

QString JsSqlDatabase::userName() const
{
    return QSqlDatabase::database(m_connName, false).userName();
}

// -----------------------------------------------------------------------------

QString JsSqlDatabase::connectOptions() const
{
    return QSqlDatabase::database(m_connName, false).connectOptions();
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::open()
{
    return QSqlDatabase::database(m_connName, false).open();
}

// -----------------------------------------------------------------------------

void JsSqlDatabase::close()
{
    if (m_closed)
        return;
    {
        QSqlDatabase db = QSqlDatabase::database(m_connName, false);
        if (db.isOpen())
            db.close();
    }
    QSqlDatabase::removeDatabase(m_connName);
    m_closed = true;
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::isOpen() const
{
    if (m_closed)
        return false;
    return QSqlDatabase::database(m_connName, false).isOpen();
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::isValid() const
{
    if (m_closed)
        return false;
    return QSqlDatabase::database(m_connName, false).isValid();
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::transaction()
{
    return QSqlDatabase::database(m_connName, false).transaction();
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::commit()
{
    return QSqlDatabase::database(m_connName, false).commit();
}

// -----------------------------------------------------------------------------

bool JsSqlDatabase::rollback()
{
    return QSqlDatabase::database(m_connName, false).rollback();
}

// -----------------------------------------------------------------------------

QJSValue JsSqlDatabase::lastError() const
{
    QJSEngine* eng = qjsEngine(this);
    if (!eng)
        return QJSValue();
    QSqlError err = QSqlDatabase::database(m_connName, false).lastError();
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
    return QSqlDatabase::database(m_connName, false).driverName();
}
