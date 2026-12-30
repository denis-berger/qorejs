#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtQmlIntegration>

// `Sys`: the process and its environment, for scripts and for any QML host with `import Qore`.
class QoreSys : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Sys)
    QML_SINGLETON
    Q_PROPERTY(qint64 pid READ pid CONSTANT)

public:
    explicit QoreSys(QObject* parent = nullptr) : QObject(parent) {}

    // A property, so there must be no method of that name (quirk #13).
    qint64 pid() const;

    Q_INVOKABLE QVariantMap env() const;
    // `def` is for a variable that is not set, not for an empty one.
    Q_INVOKABLE QString getenv(const QString& key, const QString& def = QString()) const;
    Q_INVOKABLE bool setenv(const QString& key, const QString& value) const;
    Q_INVOKABLE bool unsetenv(const QString& key) const;

    Q_INVOKABLE QString cwd() const;
    Q_INVOKABLE bool    chdir(const QString& path) const;

    // QStandardPaths::findExecutable(), empty if there is none.
    Q_INVOKABLE QString which(const QString& name) const;
    Q_INVOKABLE QString which(const QString& name, const QStringList& paths) const;

    Q_INVOKABLE QString hostname() const;
};
