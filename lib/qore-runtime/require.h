#pragma once

#include <QHash>
#include <QSet>
#include <QJSValue>
#include <QObject>
#include <QString>
#include <QStringList>

#include "native-bindings.h"

class QQmlEngine;
class EventTracker;

// The directories a BARE module name is searched in, in order (shared by
// require() and importModule()): QOREJS_PATH (colon-separated), then
// <exe-dir>/../lib/qorejs/js (a self-contained --prefix install), then
// /usr/lib/qorejs/js. Duplicates (the /usr install) are dropped.
QStringList moduleSearchDirs();

// CommonJS-style require(path). Resolution order:
//   1. relative to caller's __dirname (if path starts with ./ or ../)
//   2. moduleSearchDirs()
// Supports .js (evaluated as CJS module) and .json. Cached by realpath.
class RequireHost : public QObject {
    Q_OBJECT

public:
    RequireHost(QQmlEngine& engine, QObject* parent = nullptr);

    // Sets the script directory for the top-level script. Used as the
    // resolution base for require() calls made directly from top-level code.
    void setRootDir(const QString& dir);

    // Wires the auto-quit tracker handed to `qore:` binding plugins so their
    // async types can keep the host event loop alive. Optional — without it
    // the native loader passes nullptr (binding lifecycle becomes a no-op).
    void setTracker(EventTracker* tracker);

    Q_INVOKABLE QJSValue require(const QString& request, const QString& fromDir);

    // True once `absPath` was compiled as a CommonJS script (even if running
    // it then threw). importModule() of such a file crashes V4 (quirk #39),
    // so ModuleLoader refuses it.
    bool compiledAsScript(const QString& absPath) const { return m_scripts.contains(absPath); }

private:
    QString  resolve(const QString& request, const QString& fromDir) const;
    QJSValue loadFile(const QString& absPath);

    QQmlEngine&             m_engine;
    QHash<QString, QJSValue> m_cache; // realpath -> module.exports
    QSet<QString>            m_scripts; // realpaths compiled as CJS (quirk #39)
    QString                  m_rootDir;
    EventTracker*            m_tracker = nullptr;
    NativeBindings           m_native; // qore:<name> plugin loader
};

void installRequire(QQmlEngine& engine, RequireHost& host, const QString& rootDir);
