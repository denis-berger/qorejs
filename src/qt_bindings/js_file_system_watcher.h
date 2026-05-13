#pragma once

#include <QFileSystemWatcher>
#include <QString>
#include <QStringList>

// JS-facing wrapper for QFileSystemWatcher. Inherits QObject via the base
// class; re-exposes non-invokable public methods as Q_INVOKABLE so they
// are callable from V4. Signals fileChanged and directoryChanged are
// inherited and work via .connect() / signalToPromise() without wrapping.
class JsFileSystemWatcher : public QFileSystemWatcher {
    Q_OBJECT
public:
    Q_INVOKABLE JsFileSystemWatcher() = default;
    Q_INVOKABLE explicit JsFileSystemWatcher(const QStringList& paths)
        : QFileSystemWatcher(paths) {}

    Q_INVOKABLE bool        addPath(const QString& path)          { return QFileSystemWatcher::addPath(path); }
    Q_INVOKABLE QStringList addPaths(const QStringList& paths)    { return QFileSystemWatcher::addPaths(paths); }
    Q_INVOKABLE bool        removePath(const QString& path)       { return QFileSystemWatcher::removePath(path); }
    Q_INVOKABLE QStringList removePaths(const QStringList& paths) { return QFileSystemWatcher::removePaths(paths); }
    Q_INVOKABLE QStringList files() const                         { return QFileSystemWatcher::files(); }
    Q_INVOKABLE QStringList directories() const                   { return QFileSystemWatcher::directories(); }
};
