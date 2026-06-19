#include "event-tracker.h"

#include <QCoreApplication>
#include <QTimer>

// -----------------------------------------------------------------------------

EventTracker::EventTracker(QObject* parent)
    : QObject(parent) {}

// -----------------------------------------------------------------------------

void EventTracker::retain()
{
    ++m_count;
}

// -----------------------------------------------------------------------------

void EventTracker::release()
{
    --m_count;
    Q_ASSERT(m_count >= 0);
    maybeQuit();
}

// -----------------------------------------------------------------------------

void EventTracker::topLevelFinished()
{
    m_topLevelFinished = true;
    maybeQuit();
}

// -----------------------------------------------------------------------------

void EventTracker::maybeQuit()
{
    if (m_disabled)
        return;
    if (!m_topLevelFinished || m_count != 0)
        return;
    if (m_checkPending)
        return;
    m_checkPending = true;

    // Defer with a small wall-clock delay. V4 in Qt 6.8 interleaves Qt
    // events with Promise microtasks — a zero-shot quit fires BETWEEN two
    // `.then` steps and kills the loop mid-chain. Even a Promise.resolve()
    // microtask isn't enough when a handler returns another promise: the
    // adoption that threads the value through takes several extra
    // microtask hops, and a single-microtask check still races. 5 ms is
    // generous for any settle-up that doesn't involve real I/O, but
    // imperceptible for users; if a retain happens within 5 ms, the
    // checkQuit re-check sees count > 0 and no-ops.
    QTimer::singleShot(5, this, [this]{ checkQuit(); });
}

// -----------------------------------------------------------------------------

void EventTracker::checkQuit()
{
    m_checkPending = false;
    if (m_disabled)
        return;
    if (m_topLevelFinished && m_count == 0) {
        if (m_quitFn)
            m_quitFn();
        else
            QCoreApplication::quit();
    }
    // If count went back up, a future release() that drops it to 0 will
    // re-arm via maybeQuit().
}
