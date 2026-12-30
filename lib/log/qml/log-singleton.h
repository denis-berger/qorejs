#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration>

// `Log` in QML and, the same object, in qorejs scripts: docs/qorejs/14-logging.md. The first use
// installs the message handler. What has no comment here is as in LogCore.
class LogSingleton : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Log)
    QML_SINGLETON

    // The session of this engine. Empty in a host with one engine, and while origins are not tracked.
    Q_PROPERTY(QString origin READ origin CONSTANT)

public:
    explicit LogSingleton(QObject* parent = nullptr);

    Q_INVOKABLE QObject* get(const QString& name);
    Q_INVOKABLE void setRules(const QString& line);
    Q_INVOKABLE QVariantList history(qint64 from = 0);
    Q_INVOKABLE QObject* fileBackend(const QString& path);

    // Calls `fn(record)` on the main thread, one turn of the event loop later. A TypeError in a worker,
    // whose functions cannot run there, as for addBackend().
    Q_INVOKABLE QObject* callbackBackend(const QJSValue& fn);

    // A map as history() has them. Without `level` it is "dbg", without `time` now.
    Q_INVOKABLE void inject(const QVariantMap& rec);

    // A TypeError for a backend with settings it cannot use.
    Q_INVOKABLE void addBackend(QObject* backend);

    // Deletes it: the script's object is dead then.
    Q_INVOKABLE void removeBackend(QObject* backend);

    Q_INVOKABLE void muteChain(bool m);

    Q_INVOKABLE void trackOrigins(bool on);

    QString origin() const;

signals:
    void logged();
};
