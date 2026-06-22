#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtQmlIntegration>

// `Sys` — host-portable process/environment singleton. Reachable as `Sys.*`
// after `import Qore` in any QML host, and aliased to a bare `Sys` global by
// the qorejs host (one backing instance, two seams). Pure QtCore: no qore-core
// dependency, so it loads under qoreml / qml just like the Tui plugin.
//
// Replaces the everyday Python `os.environ`/`os.getcwd`/`os.getpid` and Node
// `process.env`/`cwd`/`pid` surface. Deliberately thin — not a Node `process`.
class QoreSys : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Sys)
    QML_SINGLETON
    Q_PROPERTY(qint64 pid READ pid CONSTANT)

public:
    explicit QoreSys(QObject* parent = nullptr) : QObject(parent) {}

    // QCoreApplication::applicationPid (property — quirk #13: don't also expose
    // a same-name Q_INVOKABLE).
    qint64 pid() const;

    // Snapshot of the process environment as a plain JS object {KEY: "value"}.
    Q_INVOKABLE QVariantMap env() const;
    // Single-variable read with optional default. The default is returned only
    // when the variable is UNSET; a set-but-empty variable yields "" (Python
    // os.environ.get / Node process.env semantics), not the default.
    Q_INVOKABLE QString getenv(const QString& key, const QString& def = QString()) const;
    // Set / unset a variable in this process (qputenv / qunsetenv).
    Q_INVOKABLE bool setenv(const QString& key, const QString& value) const;
    Q_INVOKABLE bool unsetenv(const QString& key) const;

    // Current working directory (QDir::currentPath / setCurrent).
    Q_INVOKABLE QString cwd() const;
    Q_INVOKABLE bool    chdir(const QString& path) const;

    // shutil.which — QStandardPaths::findExecutable. Empty string if not found.
    Q_INVOKABLE QString which(const QString& name) const;
    Q_INVOKABLE QString which(const QString& name, const QStringList& paths) const;

    // Local machine host name (QSysInfo — Core, no QtNetwork needed).
    Q_INVOKABLE QString hostname() const;
};
