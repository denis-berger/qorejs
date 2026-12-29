#pragma once

#include <QObject>
#include <QString>

class QQmlEngine;

// addImportPath() and importPaths(), for a script that generates a module or looks for the modules
// there are (their web/ folders, --serve-web).
class ImportPathHelper : public QObject {
    Q_OBJECT

public:
    explicit ImportPathHelper(QQmlEngine& engine, QObject* parent = nullptr)
        : QObject(parent), m_engine(engine) {}
    Q_INVOKABLE void add(const QString& path);
    Q_INVOKABLE QStringList paths() const;

private:
    QQmlEngine& m_engine;
};

void installAddImportPath(QQmlEngine& engine);
