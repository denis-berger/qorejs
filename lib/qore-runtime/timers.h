#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>

#include "js-call.h"

class QQmlEngine;
class EventTracker;
class QTimer;

// Implements setTimeout/setInterval/clearTimeout/clearInterval as globals.
// Handles increment a per-instance counter and are returned to JS as plain
// integers.
class Timers : public QObject {
    Q_OBJECT

public:
    Timers(QQmlEngine& engine, EventTracker& tracker, QObject* parent = nullptr);
    ~Timers() override;   // releases for the timers still pending

    Q_INVOKABLE int  setTimeout(QJSValue fn, int ms);
    Q_INVOKABLE int  setInterval(QJSValue fn, int ms);
    Q_INVOKABLE void clearTimeout(int handle);
    Q_INVOKABLE void clearInterval(int handle);

private:
    struct Entry {
        QTimer*   timer;
        QJSValue  fn;
        bool      repeating;
    };

    int  schedule(QJSValue fn, int ms, bool repeating);
    void cancel(int handle);
    void fire(int handle);

    QQmlEngine&        m_engine;
    EventTracker&      m_tracker;
    JsCaller           m_call;
    QHash<int, Entry>  m_entries;
    int                m_nextHandle = 1;
};

void installTimers(QQmlEngine& engine, EventTracker& tracker);
