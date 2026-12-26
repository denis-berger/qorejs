#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration>

// The `Log` QML singleton over LogCore. First access installs the message
// handler. qorejs also exposes this same instance as the bare `Log` JS global.
class LogSingleton : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Log)
    QML_SINGLETON

    // This engine's session (set by the host before load); empty in a
    // single-engine host or with tracking off. Singletons are per-engine, so a
    // served document reads its own session here.
    Q_PROPERTY(QString origin READ origin CONSTANT)

public:
    explicit LogSingleton(QObject* parent = nullptr);   // out-of-line: needs log-core.h

    // Cached per-category logger: `Log.get("net").inf(...)`.
    Q_INVOKABLE QObject* get(const QString& name);

    // `Log.setRules("net.info=false;db.debug=true")`, merged into earlier rules.
    Q_INVOKABLE void setRules(const QString& line);

    // [{level,category,file,line,time,msg,seq}, …], from record number `from` on.
    Q_INVOKABLE QVariantList history(qint64 from = 0);

    // Unregistered — configure, then addBackend:
    //   const fb = Log.fileBackend("/var/log/app.log")
    //   fb.setFilter("net", "wrn")
    //   Log.addBackend(fb)
    Q_INVOKABLE QObject* fileBackend(const QString& path);

    // `fn(record)` with the history() map, on the main thread, one loop turn late. A
    // TypeError in a worker, whose functions cannot run there; so is addBackend().
    Q_INVOKABLE QObject* callbackBackend(const QJSValue& fn);

    // Record from another process, same map shape as history(); missing
    // `level` → "dbg", missing `time` → now.
    Q_INVOKABLE void inject(const QVariantMap& rec);

    // Takes ownership. A TypeError for a backend with settings it cannot use.
    Q_INVOKABLE void addBackend(QObject* backend);

    // Deletes the backend; the JS handle dangles afterwards.
    Q_INVOKABLE void removeBackend(QObject* backend);

    // Fullscreen apps: keep records off the terminal (ring/backends still get them).
    Q_INVOKABLE void muteChain(bool m);

    // Per-session attribution in multi-engine hosts; see LogCore::setTrackOrigins.
    Q_INVOKABLE void trackOrigins(bool on);

    QString origin() const;

signals:
    // LogCore::logged: new records drained, at most once per loop turn.
    void logged();
};
