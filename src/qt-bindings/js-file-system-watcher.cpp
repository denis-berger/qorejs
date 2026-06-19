#include "js-file-system-watcher.h"
#include "../event-tracker.h"

// -----------------------------------------------------------------------------

thread_local EventTracker* JsFileSystemWatcher::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsFileSystemWatcher::JsFileSystemWatcher() = default;

// -----------------------------------------------------------------------------

JsFileSystemWatcher::JsFileSystemWatcher(const QStringList& paths)
    : QFileSystemWatcher(paths)
{
    syncTracker();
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
    if (!s_tracker)
        return;

    const bool wants = !files().isEmpty() || !directories().isEmpty();
    if (wants && !m_retained) {
        s_tracker->retain();
        m_retained = true;
    } else if (!wants && m_retained) {
        s_tracker->release();
        m_retained = false;
    }
}
