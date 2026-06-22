#pragma once

#include <QElapsedTimer>
#include <QObject>

// Monotonic stopwatch — Python `time.monotonic`/`perf_counter`,
// Node `performance.now`. V4 has only wall-clock `Date.now()`; QElapsedTimer is
// immune to system-clock changes, so it's the right tool for benchmarking and
// timeouts. Value-type wrapped as a QObject-with-member (CLAUDE.md value-type
// pattern, mirroring js-date-time.h).
class JsElapsedTimer : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsElapsedTimer() : QObject(nullptr) {}

    Q_INVOKABLE void start()              { m_t.start(); }
    Q_INVOKABLE qint64 restart()          { return m_t.restart(); }
    Q_INVOKABLE qint64 elapsed() const    { return m_t.elapsed(); }
    Q_INVOKABLE qint64 nsecsElapsed() const { return m_t.nsecsElapsed(); }
    Q_INVOKABLE bool isValid() const      { return m_t.isValid(); }
    Q_INVOKABLE void invalidate()         { m_t.invalidate(); }
    Q_INVOKABLE bool hasExpired(qint64 ms) const { return m_t.hasExpired(ms); }

private:
    QElapsedTimer m_t;
};
