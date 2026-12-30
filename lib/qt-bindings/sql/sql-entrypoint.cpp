#include "js-sql-database.h"
#include "js-sql-query.h"

#include <QJSValue>
#include <QObject>
#include <QQmlEngine>
#include <QSqlDatabase>
#include <QStringList>

class EventTracker;

// QSqlDatabase's static functions, which V4 does not call on a class: functions in JS call these
// instead. A real array, which a QStringList is not (quirk #10).
class SqlStaticHelper : public QObject {
    Q_OBJECT

public:
    explicit SqlStaticHelper(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE QStringList driverList() const { return QSqlDatabase::drivers(); }
    Q_INVOKABLE bool isDriverAvailable(const QString& name) const {
        return QSqlDatabase::isDriverAvailable(name);
    }
};

// The door of require("qore:sql"), found by name (lib/qore-runtime/native-bindings.cpp).
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* /*tracker*/)
{
    QJSValue ns = engine->newObject();

    ns.setProperty(QStringLiteral("QSqlDatabase"),
                   engine->newQMetaObject(&JsSqlDatabase::staticMetaObject));
    ns.setProperty(QStringLiteral("QSqlQuery"),
                   engine->newQMetaObject(&JsSqlQuery::staticMetaObject));

    auto* sqlHelper = new SqlStaticHelper(engine);
    QQmlEngine::setObjectOwnership(sqlHelper, QQmlEngine::CppOwnership);

    QJSValue installer = engine->evaluate(QStringLiteral(R"JS(
        (function(QSqlDatabase, helper) {
            QSqlDatabase.addDatabase = function(driver, name) {
                return name === undefined ? new QSqlDatabase(driver)
                                          : new QSqlDatabase(driver, name);
            };
            QSqlDatabase.drivers = function() {
                var qs = helper.driverList();
                var out = [];
                for (var i = 0; i < qs.length; i++) out.push(qs[i]);
                return out;
            };
            QSqlDatabase.isDriverAvailable = function(name) {
                return helper.isDriverAvailable(name);
            };
        })
    )JS"));
    installer.call({ ns.property(QStringLiteral("QSqlDatabase")),
                     engine->newQObject(sqlHelper) });

    return ns;
}

#include "sql-entrypoint.moc"
