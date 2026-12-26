#include "js-file-system-watcher.h"
#include "event-tracker.h"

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
        m_gcPin.unpin(this);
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
    if (m_retained && s_tracker)
        s_tracker->release();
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

    // Watching something is a live resource: pin against V4 GC for as long as
    // it lasts, so a script that keeps only the change handler (`w.fileChanged
    // .connect(...)`) doesn't have the watcher collected under it. Independent
    // of the tracker, which may not be installed on this thread.
    if (wants)
        m_gcPin.pin(this);
    else
        m_gcPin.unpin(this);

    if (!s_tracker)
        return;

    if (wants && !m_retained) {
        s_tracker->retain();
        m_retained = true;
    } else if (!wants && m_retained) {
        s_tracker->release();
        m_retained = false;
    }
}
