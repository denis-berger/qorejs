#pragma once

#include <QHash>
#include <QObject>
#include <QReadWriteLock>
#include <QRegularExpression>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include "log-core.h"   // LogRecord full definition (emitRecord takes it by ref)

// Severity ranking of QtMsgType. Qt's enum values are NOT in severity order
// (QtInfoMsg = 4 numerically, between Warning and Critical alphabetically but
// above them as an int), so compare via this rank, not the raw QtMsgType.
// Higher rank = more severe. Fatal is unreachable from a log call (err() maps
// to Critical) but ranked highest for correctness.
inline int logSeverityRank(QtMsgType t)
{
    switch (t) {
    case QtDebugMsg:    return 0;
    case QtInfoMsg:     return 1;
    case QtWarningMsg:  return 2;
    case QtCriticalMsg: return 3;
    case QtFatalMsg:    return 4;
    default:            return 3;
    }
}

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
// Per-backend filter: each backend keeps its own category→min-level table,
// checked by `accepts()` (LogCore calls it before emitRecord). This is
// INDEPENDENT of the source gate — a record the host let through to stderr can
// still be suppressed by a backend's filter (e.g. a file backend that only
// wants warnings+). A filter key may be an exact category ("net") OR a glob
// ("js.*", "*") — mirroring Qt's QT_LOGGING_RULES category wildcard intuition
// (spike §8 #3): `*` matches any run of characters including dots, so `js.*`
// matches `js.net` and `js.net.sub`. On a match lookup accepts() prefers the
// MOST SPECIFIC rule (exact always beats a glob; among globs the one with the
// longest literal — most non-`*` chars — wins; equal specificity → last set
// wins), then falls back to the default level. This is the per-backend second
// gate; the SOURCE side already has its own wildcards via setFilterRules.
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

    // True iff `r` meets this backend's per-category/default minimum. LogCore
    // calls this before emitRecord so backends don't reimplement the gate.
    bool accepts(const LogRecord& r) const;

private:
    // A compiled glob filter key ("js.*" → anchored regex + specificity = count
    // of non-`*` chars, for most-specific-match precedence in accepts()).
    struct GlobFilter {
        QRegularExpression re;
        int specificity = 0;
        int rank = 0;
    };

    mutable QReadWriteLock m_filterLock;   // setFilter (main thread) vs accepts (emitting thread)
    QHash<QString, int> m_filters;         // exact category → severity rank (m_filterLock, write)
    QVector<GlobFilter> m_globs;           // glob patterns, insertion-ordered (m_filterLock, write)
    int m_defaultRank = 0;                 // accept all by default (m_filterLock, write)
};
