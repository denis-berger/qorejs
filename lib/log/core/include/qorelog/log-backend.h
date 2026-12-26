#pragma once

#include <QAtomicInt>
#include <QDeadlineTimer>
#include <QObject>
#include <QReadWriteLock>
#include <QString>
#include <QtGlobal>

#include <qorelog/log-core.h>
#include <qorelog/log-filter.h>

namespace QoreLog {

// An additional sink. Stderr stays with the chained host handler; a backend
// receives records that passed the category gate, then its own filter.
class LogBackend : public QObject {
    Q_OBJECT

public:
    explicit LogBackend(QObject* parent = nullptr) : QObject(parent) {}

    // Called only for accepted records. Runs on the emitting thread, so it
    // must be thread-safe — unless deferred(). What a deferred one logs itself goes
    // to the others only; what an inline one logs Qt prints on stderr, see report().
    virtual void emitRecord(const LogRecord& r) = 0;

    // true → drained on the main thread from the event loop instead of inline
    // (for sinks touching main-thread state: sockets, terminal cells).
    virtual bool deferred() const { return false; }

    // The process ends: send what is still here, until `deadline` at the latest.
    // Main thread, no event loop. May be called more than once.
    virtual void finish(const QDeadlineTimer& deadline) { Q_UNUSED(deadline) }

    // What is wrong with the settings of this backend, empty if nothing.
    virtual QString problem() const { return {}; }

    // Levels: "dbg"/"inf"/"wrn"/"err" (or long forms), "off". See LogFilter. An
    // unknown one changes nothing and is LogCore::misuse().
    Q_INVOKABLE void setFilter(const QString& category, const QString& minLevel);
    Q_INVOKABLE void setDefaultLevel(const QString& minLevel);

    void setFilter(const QString& category, QtMsgType minLevel);
    void setDefaultLevel(QtMsgType minLevel);

    // Accept only records from this session (empty = any). Kept apart from the
    // category rules and survives clearFilters(): the rules may belong to a
    // remote peer, the origin is the host's containment and must not be
    // widened by it. Needs LogCore::setTrackOrigins(true).
    Q_INVOKABLE void setOriginFilter(const QString& origin);

    Q_INVOKABLE void clearFilters();

    bool accepts(const LogRecord& r) const;

protected:
    // A warning about this backend itself, which it does not get.
    void report(const QString& what) const;

private:
    friend class LogCore;
    void misusedLevel(const QString& level) const;

    QAtomicInt m_removed{0};
    mutable QReadWriteLock m_filterLock;   // set on main thread, read on emitting thread
    LogFilter m_filter;
    QString   m_origin;
};

} // namespace QoreLog
