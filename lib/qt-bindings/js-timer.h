#pragma once

#include <QTimer>
#include "gc-pin.h"

class EventTracker;

// QTimer for scripts. While it runs it keeps the process.
//
// `interval` is a property, which would hide a method of that name (quirk #13).
class JsTimer : public QTimer {
    Q_OBJECT

    Q_PROPERTY(int interval READ interval WRITE setIntervalProp NOTIFY intervalChanged)
    Q_PROPERTY(bool singleShot READ isSingleShot WRITE setSingleShot)

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsTimer();
    ~JsTimer() override;

    // An interval is 0..2147483647 ms, anything else throws a RangeError: Qt would not
    // start the timer. A double, because V4 wraps a number around to make an int of it.
    Q_INVOKABLE void start(double msec);
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();

    Q_INVOKABLE bool isActive() const     { return QTimer::isActive(); }
    Q_INVOKABLE bool isSingleShot() const { return QTimer::isSingleShot(); }
    Q_INVOKABLE void setSingleShot(bool s) { QTimer::setSingleShot(s); }
    Q_INVOKABLE void setInterval(double msec) { setIntervalProp(msec); }

    Q_INVOKABLE int  timerId() const { return QTimer::timerId(); }

    void setIntervalProp(double msec);

signals:
    void intervalChanged();

private slots:
    void onTimeout();

private:
    void retainTracker()  { m_alive.begin(this, s_tracker); }
    void releaseTracker() { m_alive.end(this, s_tracker); }

    static thread_local EventTracker* s_tracker;
    KeepAlive m_alive;          // while it runs
};
