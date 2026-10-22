#pragma once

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
    // must be thread-safe — unless deferred().
    virtual void emitRecord(const LogRecord& r) = 0;

    // true → drained on the main thread from the event loop instead of inline
    // (for sinks touching main-thread state: sockets, terminal cells).
    virtual bool deferred() const { return false; }

    // Levels: "dbg"/"inf"/"wrn"/"err" (or long forms). See LogFilter.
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

private:
    mutable QReadWriteLock m_filterLock;   // set on main thread, read on emitting thread
    LogFilter m_filter;
    QString   m_origin;
};

} // namespace QoreLog
