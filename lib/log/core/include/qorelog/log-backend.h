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

// One more place for records, besides the previous message handler. It gets what the rules of the
// categories and its own filter let through.
class LogBackend : public QObject {
    Q_OBJECT

public:
    explicit LogBackend(QObject* parent = nullptr) : QObject(parent) {}

    // On the thread that logs, so it has to be thread-safe, unless deferred(). What a deferred one logs
    // itself goes to the others only; what another one logs Qt prints on stderr, see report().
    virtual void emitRecord(const LogRecord& r) = 0;

    // True: called on the main thread, from the event loop. For sockets and the terminal.
    virtual bool deferred() const { return false; }

    // The process ends: send what is still here, until `deadline` at the latest.
    // Main thread, no event loop. May be called more than once.
    virtual void finish(const QDeadlineTimer& deadline) { Q_UNUSED(deadline) }

    // What is wrong with the settings of this backend, empty if nothing.
    virtual QString problem() const { return {}; }

    // Levels as in LogFilter. An unknown one changes nothing and is LogCore::misuse().
    Q_INVOKABLE void setFilter(const QString& category, const QString& minLevel);
    Q_INVOKABLE void setDefaultLevel(const QString& minLevel);

    void setFilter(const QString& category, QtMsgType minLevel);
    void setDefaultLevel(QtMsgType minLevel);

    // Only records of this session, empty for any. Not a rule of the filter, and clearFilters() leaves
    // it: the rules may come from a peer, who must not reach other sessions with them. Needs
    // LogCore::setTrackOrigins(true).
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
