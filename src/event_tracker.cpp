#include "event_tracker.h"

#include <QCoreApplication>
#include <QTimer>

EventTracker::EventTracker(QObject* parent) : QObject(parent) {}

void EventTracker::retain() {
    ++m_count;
}

void EventTracker::release() {
    --m_count;
    Q_ASSERT(m_count >= 0);
    maybeQuit();
}

void EventTracker::topLevelFinished() {
    m_topLevelFinished = true;
    maybeQuit();
}

void EventTracker::maybeQuit() {
    if (m_disabled) return;
    if (m_topLevelFinished && m_count == 0) {
        // Defer to next tick. Re-check the condition then: a slot running
        // right now might still retain() before the deferred call fires
        // (e.g. clearInterval followed by setTimeout in the same callback),
        // or call exit() which flips m_disabled.
        QTimer::singleShot(0, this, [this]{
            if (m_disabled) return;
            if (m_topLevelFinished && m_count == 0) {
                QCoreApplication::quit();
            }
        });
    }
}
