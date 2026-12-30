#pragma once

#include <QObject>

#include <functional>

// Counts what is pending, so that a script ends by itself when its top level has finished and there is
// nothing left to wait for. Whatever waits (a timer, a promise, a watcher) calls retain(), and release()
// when that is over. One per thread (quirk #22).
class EventTracker : public QObject {
    Q_OBJECT

public:
    explicit EventTracker(QObject* parent = nullptr);
    ~EventTracker() override;    // what the deleted engines have left behind releases it here

    void retain();
    void release();

    // The main script has run. Quits if nothing is pending.
    void topLevelFinished();

    // For good. exit() calls it: a racing auto-quit would end with 0.
    void disableAutoQuit() { m_disabled = true; }
    bool autoQuitDisabled() const { return m_disabled; }

    // What to do instead of QCoreApplication::quit(), which is for the main thread: a worker leaves its
    // own event loop.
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
