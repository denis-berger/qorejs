#include "js-timer.h"
#include "event-tracker.h"

// -----------------------------------------------------------------------------

thread_local EventTracker* JsTimer::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsTimer::JsTimer()
{
    // Listen to our own timeout so single-shot timers release on fire.
    // User callbacks attached later run after this internal handler.
    connect(this, &QTimer::timeout, this, &JsTimer::onTimeout);
}

// -----------------------------------------------------------------------------

JsTimer::~JsTimer()
{
    releaseTracker();
}

// -----------------------------------------------------------------------------

void JsTimer::start(int msec)
{
    retainTracker();
    QTimer::start(msec);
}

// -----------------------------------------------------------------------------

void JsTimer::start()
{
    retainTracker();
    QTimer::start();
}

// -----------------------------------------------------------------------------

void JsTimer::stop()
{
    QTimer::stop();
    releaseTracker();
}

// -----------------------------------------------------------------------------

void JsTimer::onTimeout()
{
    if (isSingleShot())
        releaseTracker();
}

// -----------------------------------------------------------------------------

void JsTimer::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

// -----------------------------------------------------------------------------

void JsTimer::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}
