#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QString>

class QQmlEngine;
class EventTracker;
class RequireHost;

// importModule(path), in every mode. An absolute path is taken as it is. `./` and `../` start at the
// directory of the calling CommonJS module, else of the main script or document (an ES module cannot
// say where it is; its static imports are relative to it). A bare name goes through moduleSearchDirs()
// (require.h). Without an extension it is .mjs, then .js. Each real path once.

class ModuleLoader : public QObject {
    Q_OBJECT

public:
    explicit ModuleLoader(QQmlEngine& engine, QObject* parent = nullptr);

    Q_INVOKABLE QJSValue load(const QString& path, const QString& fromDir);

    // The same engine's require() host: a file it compiled as a script is
    // refused here with a TypeError instead of crashing V4 (quirk #39), and its
    // root directory is the base for a relative path from no module.
    void setRequireHost(RequireHost* host);

private:
    QString  resolve(const QString& request, const QString& fromDir) const;

    QQmlEngine&              m_engine;
    QHash<QString, QJSValue> m_cache; // canonical path → namespace object
    QHash<QString, QJSValue> m_failed; // canonical path → what it threw
    RequireHost*             m_require = nullptr;
};

void installEsmLoader(QQmlEngine& engine, ModuleLoader& loader);

// Load a .mjs file as the main script via engine.importModule().
// Returns the exit code as runJsFile() does (runner.h).
int runEsmFile(QQmlEngine& engine, EventTracker& tracker,
               const QString& path);
