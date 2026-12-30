#include "js-file-system-watcher.h"

// -----------------------------------------------------------------------------

thread_local EventTracker* JsFileSystemWatcher::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsFileSystemWatcher::JsFileSystemWatcher()
{
    watchForLosses();
}

// -----------------------------------------------------------------------------

JsFileSystemWatcher::JsFileSystemWatcher(const QStringList& paths)
    : QFileSystemWatcher(paths)
{
    watchForLosses();
    // Made by a script, which owns it from here on; GcPin leaves an object alone that
    // no engine has seen. The second look, once it has an engine, lets the pin follow
    // that engine.
    QQmlEngine::setObjectOwnership(this, QQmlEngine::JavaScriptOwnership);
    syncTracker();
    QMetaObject::invokeMethod(this, [this] {
        m_alive.end(this, s_tracker);
        syncTracker();
    }, Qt::QueuedConnection);
}

// -----------------------------------------------------------------------------

void JsFileSystemWatcher::watchForLosses()
{
    // Queued: after the script's handlers, which may watch the file again.
    connect(this, &QFileSystemWatcher::fileChanged, this, &JsFileSystemWatcher::syncTracker,
            Qt::QueuedConnection);
    connect(this, &QFileSystemWatcher::directoryChanged, this, &JsFileSystemWatcher::syncTracker,
            Qt::QueuedConnection);
}

// -----------------------------------------------------------------------------

JsFileSystemWatcher::~JsFileSystemWatcher()
{
    m_alive.end(this, s_tracker);
}

// -----------------------------------------------------------------------------

bool JsFileSystemWatcher::addPath(const QString& path)
{
    const bool ok = QFileSystemWatcher::addPath(path);
    syncTracker();
    return ok;
}

// -----------------------------------------------------------------------------

QStringList JsFileSystemWatcher::addPaths(const QStringList& paths)
{
    auto failed = QFileSystemWatcher::addPaths(paths);
    syncTracker();
    return failed;
}

// -----------------------------------------------------------------------------

bool JsFileSystemWatcher::removePath(const QString& path)
{
    const bool ok = QFileSystemWatcher::removePath(path);
    syncTracker();
    return ok;
}

// -----------------------------------------------------------------------------

QStringList JsFileSystemWatcher::removePaths(const QStringList& paths)
{
    auto failed = QFileSystemWatcher::removePaths(paths);
    syncTracker();
    return failed;
}

// -----------------------------------------------------------------------------

void JsFileSystemWatcher::syncTracker()
{
    const bool wants = !files().isEmpty() || !directories().isEmpty();
    if (wants)
        m_alive.begin(this, s_tracker);
    else
        m_alive.end(this, s_tracker);
}
