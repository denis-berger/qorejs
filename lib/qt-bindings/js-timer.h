#pragma once

#include <QTimer>
#include "gc-pin.h"

class EventTracker;

// JS-facing QTimer wrapper. Retains the auto-quit tracker while the timer
// is running so `new QTimer(); t.timeout.connect(fn); t.start(ms)` doesn't
// die immediately after top-level finishes.
//
// Q_PROPERTY shadows same-name Q_INVOKABLE methods in V4, so `interval`
// is exposed only as a property (`t.interval` / `t.interval = N`). The
// Q_INVOKABLE getter was previously here but unreachable — see CLAUDE.md
// quirk #13.
class JsTimer : public QTimer {
    Q_OBJECT

    Q_PROPERTY(int interval READ interval WRITE setIntervalProp NOTIFY intervalChanged)
    Q_PROPERTY(bool singleShot READ isSingleShot WRITE setSingleShot)

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsTimer();
    ~JsTimer() override;

    Q_INVOKABLE void start(int msec);
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();

    Q_INVOKABLE bool isActive() const     { return QTimer::isActive(); }
    Q_INVOKABLE bool isSingleShot() const { return QTimer::isSingleShot(); }
    Q_INVOKABLE void setSingleShot(bool s) { QTimer::setSingleShot(s); }
    Q_INVOKABLE void setInterval(int msec) { setIntervalProp(msec); }

    Q_INVOKABLE int  timerId() const { return QTimer::timerId(); }

    void setIntervalProp(int msec) { QTimer::setInterval(msec); emit intervalChanged(); }

signals:
    void intervalChanged();

private slots:
    void onTimeout();

private:
    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;
    bool m_retained = false;
    GcPin m_gcPin;              // not collectable while retained (see gc-pin.h)
};
