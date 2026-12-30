#pragma once

#include <QFileSystemWatcher>
#include <QString>
#include <QStringList>

#include "gc-pin.h"

class EventTracker;

// QFileSystemWatcher for scripts. While it watches anything it keeps the process. Qt stops watching
// a file that is deleted or replaced, and tells only through files(): looked at after each signal.
class JsFileSystemWatcher : public QFileSystemWatcher {
    Q_OBJECT

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsFileSystemWatcher();
    Q_INVOKABLE explicit JsFileSystemWatcher(const QStringList& paths);
    ~JsFileSystemWatcher() override;

    Q_INVOKABLE bool        addPath(const QString& path);
    Q_INVOKABLE QStringList addPaths(const QStringList& paths);
    Q_INVOKABLE bool        removePath(const QString& path);
    Q_INVOKABLE QStringList removePaths(const QStringList& paths);
    Q_INVOKABLE QStringList files() const                         { return QFileSystemWatcher::files(); }
    Q_INVOKABLE QStringList directories() const                   { return QFileSystemWatcher::directories(); }

private:
    void watchForLosses();
    void syncTracker();

    static thread_local EventTracker* s_tracker;
    bool m_retained = false;
    GcPin m_gcPin;              // not collectable while watching
};
