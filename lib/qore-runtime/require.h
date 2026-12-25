#pragma once

#include <QHash>
#include <QSet>
#include <QJSValue>
#include <QObject>
#include <QString>
#include <QStringList>

#include <initializer_list>

#include "js-call.h"
#include "native-bindings.h"

class QQmlEngine;
class EventTracker;

// The directories a BARE module name is searched in, in order (shared by
// require() and importModule()): QOREJS_PATH (colon-separated), then
// <exe-dir>/../lib/qorejs/js (a self-contained --prefix install), then
// /usr/lib/qorejs/js. Duplicates (the /usr install) are dropped.
QStringList moduleSearchDirs();

// Finds the file a module path means: `path` itself, else with one of the
// extensions, which is then appended to it. (Shared by both loaders.)
bool findModuleFile(QString& path, std::initializer_list<const char*> extensions);

// CommonJS-style require(path). Resolution order:
//   1. relative to caller's __dirname (if path starts with ./ or ../)
//   2. moduleSearchDirs()
// Supports .js (evaluated as CJS module) and .json. Cached by realpath.
class RequireHost : public QObject {
    Q_OBJECT

public:
    RequireHost(QQmlEngine& engine, QObject* parent = nullptr);

    // The directory a relative require() starts from when no module makes it:
    // the top-level script, a QML document. May change later (a Session learns
    // its document after the globals are installed).
    void setRootDir(const QString& dir);
    QString rootDir() const { return m_rootDir; }

    // Wires the auto-quit tracker handed to `qore:` binding plugins so their
    // async types can keep the host event loop alive. Optional — without it
    // the native loader passes nullptr (binding lifecycle becomes a no-op).
    void setTracker(EventTracker* tracker);

    Q_INVOKABLE QJSValue require(const QString& request, const QString& fromDir);

    // True once `absPath` was compiled as a script (even if running it then
    // threw): by require(), or as the main script. importModule() of such a
    // file crashes V4 (quirk #39), so ModuleLoader refuses it.
    bool compiledAsScript(const QString& absPath) const { return m_scripts.contains(absPath); }
    void setMainScript(const QString& path);

    // The loader behind a module's own importModule().
    void setModuleLoader(QObject* loader) { m_moduleLoader = loader; }

private:
    QString  resolve(const QString& request, const QString& fromDir) const;
    QJSValue loadFile(const QString& absPath);

    QQmlEngine&             m_engine;
    QHash<QString, QJSValue> m_cache; // realpath -> module.exports
    QSet<QString>            m_scripts; // realpaths compiled as scripts (quirk #39)
    JsCaller                 m_call;
    QString                  m_rootDir;
    EventTracker*            m_tracker = nullptr;
    QObject*                 m_moduleLoader = nullptr;
    NativeBindings           m_native; // qore:<name> plugin loader
};

void installRequire(QQmlEngine& engine, RequireHost& host, const QString& rootDir);
