#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QString>

#include "native-bindings.h"

class QQmlEngine;
class EventTracker;

// CommonJS-style require(path). Resolution order:
//   1. relative to caller's __dirname (if path starts with ./ or ../)
//   2. QOREJS_PATH (colon-separated)
//   3. /usr/lib/qorejs/js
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

private:
    QString  resolve(const QString& request, const QString& fromDir) const;
    QJSValue loadFile(const QString& absPath);

    QQmlEngine&             m_engine;
    QHash<QString, QJSValue> m_cache; // realpath -> module.exports
    QString                  m_rootDir;
    EventTracker*            m_tracker = nullptr;
    NativeBindings           m_native; // qore:<name> plugin loader
};

void installRequire(QQmlEngine& engine, RequireHost& host, const QString& rootDir);
