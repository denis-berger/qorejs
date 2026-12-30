#include "js-timer.h"
#include "js-args.h"

#include <limits>

// -----------------------------------------------------------------------------

thread_local EventTracker* JsTimer::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsTimer::JsTimer()
{
    // A single shot ends with it. The script's handlers come after this one.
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
