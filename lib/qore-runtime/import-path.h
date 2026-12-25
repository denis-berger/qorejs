#pragma once

#include <QObject>
#include <QString>

class QQmlEngine;

// Helper QObject that hosts the `addImportPath()` / `importPaths()` globals.
// The engine's QML import path is fixed at startup (addHostImportPaths,
// native-bindings.cpp); a script that MAKES a module at runtime — the rung-5
// remote-UI client codegens its `Device` proxy module into a temp dir
// (plans/009-tui-remote.md §6.2) — needs to add that dir before the document
// importing it is loaded. A reader of the list (`importPaths()`) walks it for
// on-disk modules — the serve-web host mounts their web/ folders (§9.14).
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
