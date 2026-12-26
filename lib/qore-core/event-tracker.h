#pragma once

#include <QObject>

#include <functional>

// Tracks outstanding async operations so the interpreter can auto-quit when
// top-level evaluation has finished and there is nothing left to wait on.
//
// Each binding (timer, promise, watcher, ...) calls retain() while it is
// pending and release() when it resolves/cancels. When the count hits zero
// AND top-level has finished, we ask the event loop to quit.
class EventTracker : public QObject {
    Q_OBJECT

public:
    explicit EventTracker(QObject* parent = nullptr);

    void retain();
    void release();

    // Called once the top-level script (or QML component) has finished
    // executing. If async count is already zero, schedules a quit.
    void topLevelFinished();

    // Inhibit auto-quit permanently. Called by exit() so the user-chosen
    // exit code can't be clobbered by a racing auto-quit-with-0.
    void disableAutoQuit() { m_disabled = true; }
    bool autoQuitDisabled() const { return m_disabled; }

    // Override what "quit" means for this tracker. Default is
    // QCoreApplication::quit(), which only works on the main thread. Workers
    // install a callback that exits their local QEventLoop instead.
    void setQuitFn(std::function<void()> fn) { m_quitFn = std::move(fn); }

    int count() const { return m_count; }

private:
    void maybeQuit();
    void checkQuit();

    int  m_count            = 0;
    bool m_topLevelFinished = false;
    bool m_disabled         = false;
    bool m_checkPending     = false;
    std::function<void()> m_quitFn;
};
