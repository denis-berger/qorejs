#pragma once

#include <QTimer>

class JsTimer : public QTimer {
    Q_OBJECT
    Q_PROPERTY(int interval READ interval WRITE setInterval NOTIFY intervalChanged)
    Q_PROPERTY(bool singleShot READ isSingleShot WRITE setSingleShot)
public:
    Q_INVOKABLE JsTimer() = default;

    Q_INVOKABLE void start(int msec) { QTimer::start(msec); }
    Q_INVOKABLE void start()         { QTimer::start(); }
    Q_INVOKABLE void stop()          { QTimer::stop(); }

    Q_INVOKABLE int  interval() const      { return QTimer::interval(); }
    Q_INVOKABLE void setInterval(int msec) { QTimer::setInterval(msec); emit intervalChanged(); }

    Q_INVOKABLE bool isActive() const    { return QTimer::isActive(); }
    Q_INVOKABLE bool isSingleShot() const { return QTimer::isSingleShot(); }
    Q_INVOKABLE void setSingleShot(bool s) { QTimer::setSingleShot(s); }

    Q_INVOKABLE int  timerId() const { return QTimer::timerId(); }

signals:
    void intervalChanged();
};
