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

// Where require() and importModule() look for a BARE module name, in this order: QOREJS_PATH (separated
// by colons), <exe-dir>/../lib/qorejs/js (an install to any prefix), /usr/lib/qorejs/js. Each once.
QStringList moduleSearchDirs();

// Finds the file a module path means: `path` itself, else with one of the
// extensions, which is then appended to it. (Shared by both loaders.)
bool findModuleFile(QString& path, std::initializer_list<const char*> extensions);

// require(path): `./` and `../` start at the directory of the caller, bare names go through
// moduleSearchDirs(). A .js file runs as a CommonJS module, a .json file is parsed. Each real path once.
class RequireHost : public QObject {
    Q_OBJECT

public:
    RequireHost(QQmlEngine& engine, QObject* parent = nullptr);

    // The directory a relative require() starts from when no module makes it:
    // the top-level script, a QML document. May change later (a Session learns
    // its document after the globals are installed).
    void setRootDir(const QString& dir);
    QString rootDir() const { return m_rootDir; }

    // Given to the `qore:` plugins, whose types keep the event loop alive with it. Without one they do
    // not.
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
