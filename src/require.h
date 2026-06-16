#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QString>

class QQmlEngine;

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

    Q_INVOKABLE QJSValue require(const QString& request, const QString& fromDir);

private:
    QString  resolve(const QString& request, const QString& fromDir) const;
    QJSValue loadFile(const QString& absPath);

    QQmlEngine&             m_engine;
    QHash<QString, QJSValue> m_cache; // realpath -> module.exports
    QString                  m_rootDir;
};

void installRequire(QQmlEngine& engine, RequireHost& host, const QString& rootDir);
