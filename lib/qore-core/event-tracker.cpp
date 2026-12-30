#include "event-tracker.h"
#include "gc-pin.h"

#include <QCoreApplication>
#include <QTimer>

// -----------------------------------------------------------------------------

EventTracker::EventTracker(QObject* parent)
    : QObject(parent) {}

EventTracker::~EventTracker()
{
    GcPin::deleteLeftovers();
}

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

    // Not at once, and not after 0 ms: V4 lets events run between the steps of a .then() chain, and the
    // quit would cut it off. 5 ms are enough for a chain that waits for no I/O, and nobody notices them.
    // checkQuit() looks at the count again (quirk #5).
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
    // Else the release() that brings it back to 0 starts this anew.
}
