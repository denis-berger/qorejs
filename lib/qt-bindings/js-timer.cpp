#include "js-timer.h"
#include "event-tracker.h"
#include "js-args.h"

#include <limits>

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

static bool checkInterval(const QObject* self, double msec)
{
    if (msec >= 0 && msec <= std::numeric_limits<int>::max())
        return true;
    throwFor(self, QJSValue::RangeError,
             QStringLiteral("interval out of range: %1 ms").arg(msec));
    return false;
}

void JsTimer::start(double msec)
{
    if (!checkInterval(this, msec))
        return;
    retainTracker();
    QTimer::start(int(msec));
}

// -----------------------------------------------------------------------------

void JsTimer::setIntervalProp(double msec)
{
    if (!checkInterval(this, msec))
        return;
    QTimer::setInterval(int(msec));
    emit intervalChanged();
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
