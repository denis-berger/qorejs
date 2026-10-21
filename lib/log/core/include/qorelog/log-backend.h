#pragma once

#include <QObject>
#include <QReadWriteLock>
#include <QString>
#include <QtGlobal>

#include <qorelog/log-core.h>     // LogRecord full definition (emitRecord takes it by ref)
#include <qorelog/log-filter.h>   // LogFilter (the per-backend category→level matcher) + logSeverityRank

namespace QoreLog {

// LogBackend — a pluggable sink for records that have already passed the source
// gate (the category level, checked pre-handler) AND survived the implicit
// stderr chain. Backends are ADDITIONAL sinks: stderr routing stays owned by
// the chained host handler (qorejs's scriptMessageHandler / qoreml's), so a
// backend exists to do something the host doesn't — write to a file, a TUI
// scrollback, a network socket, a LogView model. Registered via
// `Log.addBackend(fb)`; LogCore fans every record out to each registered
// backend after the chain (plan §5.2).
//
// Fan-out is SYNCHRONOUS in the handler (runs on the EMITTING thread — a
// Worker's log reaches a backend on the worker thread), so a backend's
// emitRecord must be thread-safe (FileBackend serializes its writes). The
// deferred main-thread flush (plan §6.5 / §2.2) is deferred until a backend
// that can't be touched synchronously (LogView, mid-frame) exists; a
// synchronous FileBackend needs neither the event loop nor exit-drain.
//
// Per-backend filter: each backend keeps its own LogFilter (a category→min-level
// matcher, see log-filter.h), checked by `accepts()` (LogCore calls it before
// emitRecord). This is INDEPENDENT of the source gate — a record the host let
// through to stderr can still be suppressed by a backend's filter (e.g. a file
// backend that only wants warnings+). Filter-key semantics (exact vs glob,
// most-specific-match precedence) live in LogFilter; LogBackend only adds the
// thread lock (setFilter on the main thread vs accepts on the emitting thread).
class LogBackend : public QObject {
    Q_OBJECT

public:
    explicit LogBackend(QObject* parent = nullptr) : QObject(parent) {}

    // Emit a record that already passed this backend's filter (LogCore calls
    // accepts() first). Implementations must be thread-safe.
    virtual void emitRecord(const LogRecord& r) = 0;

    // Frame-sensitivity: false (default) → the backend is written SYNCHRONOUSLY
    // in the handler on the emitting thread (FileBackend — a plain file write is
    // safe anywhere and wants no event loop). true → the backend touches shared
    // main-thread state that a mid-frame / cross-thread write would corrupt (a
    // LogView's terminal cells, a network sink's socket), so LogCore drains it
    // on the MAIN thread via the deferred flush (plan §2.2/§6.5) instead of
    // inline. A deferred backend's emitRecord therefore always runs on the main
    // thread and need not be thread-safe.
    virtual bool deferred() const { return false; }

    // Per-category minimum level: records in `category` below `minLevel` are
    // suppressed by accepts(). JS-friendly level strings: "dbg"/"inf"/"wrn"/
    // "err" (also the long forms). Unknown → no rule installed.
    Q_INVOKABLE void setFilter(const QString& category, const QString& minLevel);

    // Default minimum for categories without an explicit rule (default "dbg" —
    // accept everything the source gate let through).
    Q_INVOKABLE void setDefaultLevel(const QString& minLevel);

    // C++ forms taking a QtMsgType (not invokable — JS keeps the string API).
    void setFilter(const QString& category, QtMsgType minLevel);
    void setDefaultLevel(QtMsgType minLevel);

    // Restrict this backend to records carrying `origin` — the per-session
    // attribution of plans/tui-remote.md §6.4, so a per-peer sink on a
    // multi-engine host cannot ship one client's records to another. Empty
    // (default) accepts every origin, i.e. the historical behavior.
    //
    // Deliberately NOT part of LogFilter and deliberately NOT reset by
    // clearFilters(): the category rules are the PEER's subscription (it sends
    // them, and clearFilters is how a new subscription starts clean), while the
    // origin is the HOST's containment decision. A peer must not be able to
    // widen it. Needs LogCore::setTrackOrigins(true) to be meaningful — with
    // tracking off every record's origin is empty and a non-empty filter
    // accepts nothing.
    Q_INVOKABLE void setOriginFilter(const QString& origin);

    // Drop every rule and restore the accept-all default (LogFilter::clear).
    // Filters are additive, so this is how a backend whose subscription is owned
    // by a transient peer (the tui-remote log channel: one client sets a filter,
    // the next expects a clean slate) resets between peers.
    Q_INVOKABLE void clearFilters();

    // True iff `r` meets this backend's per-category/default minimum. LogCore
    // calls this before emitRecord so backends don't reimplement the gate.
    bool accepts(const LogRecord& r) const;

private:
    mutable QReadWriteLock m_filterLock;   // setFilter (main thread) vs accepts (emitting thread)
    LogFilter m_filter;                    // guarded by m_filterLock
    QString   m_origin;                    // session scope, "" = any (m_filterLock)
};

} // namespace QoreLog
