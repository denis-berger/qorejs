#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QString>

class QQmlEngine;
class EventTracker;

// ES module loader. Two roles:
//   1. ModuleLoader QObject — exposed as importModule() JS global for dynamic
//      ES module loading from any script mode (JS, QML, .mjs).
//   2. runEsmFile() — loads a .mjs main script via engine.importModule().
//
// Resolution order (same as require):
//   1. Absolute path → use directly
//   2. Relative path (./, ../) → resolve against caller's __dirname
//   3. moduleSearchDirs() (require.h): QOREJS_PATH, the prefix install,
//      /usr/lib/qorejs/js
// Tries .mjs then .js extensions. Cached by canonical path.

class ModuleLoader : public QObject {
    Q_OBJECT

public:
    explicit ModuleLoader(QQmlEngine& engine, QObject* parent = nullptr);

    Q_INVOKABLE QJSValue load(const QString& path, const QString& fromDir);

private:
    QString  resolve(const QString& request, const QString& fromDir) const;

    QQmlEngine&              m_engine;
    QHash<QString, QJSValue> m_cache; // canonical path → namespace object
};

void installEsmLoader(QQmlEngine& engine, ModuleLoader& loader,
                      const QString& rootDir);

// Load a .mjs file as the main script via engine.importModule().
// Returns exit code: -1 = enter event loop, 1 = load error.
int runEsmFile(QQmlEngine& engine, EventTracker& tracker,
               const QString& path);
