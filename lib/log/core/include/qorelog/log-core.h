#pragma once

#include <QObject>
#include <QAtomicInt>
#include <QHash>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

class QLoggingCategory;

namespace QoreLog {

class LogBackend;

// A captured record — the shape that flows through the dispatch plane. All
// fields come from QMessageLogContext: `category`/`file`/`line` are filled by
// Qt for QML console.* independent of QT_MESSAGELOGCONTEXT (quirk #35); C++
// qC* records carry the category name explicitly; JS Log.get().*() records
// carry the category but null file/line (no JS frame in QMessageLogContext).
// `timestampMs` is stamped in the handler (epoch ms) — a cheap clock read
// behind the source gate, paying for the ring (history/LogView) and backends
// (FileBackend) that want it.
// `origin` names the SESSION the record was emitted from — empty for everything
// logged by the host itself, and empty always unless origin tracking is on
// (LogCore::setTrackOrigins). It exists because LogCore is process-global while
// a `--serve` host runs one engine per client (plans/tui-remote.md §6.4): a
// per-peer backend must be able to keep one tenant's records off another's
// socket. See setTrackOrigins for how the value is discovered.
struct LogRecord {
    QtMsgType type = QtDebugMsg;
    QString category;
    QString file;
    int line = 0;
    QString msg;
    qint64 timestampMs = 0;
    QString origin;
};

// Resolves the session a QObject belongs to, for event-origin attribution
// (LogCore::setTrackOrigins). Called on the event-loop thread before every
// delivery while tracking is on, so it must be cheap; return empty for an
// object outside any session. The Log QML module installs one that reads
// `logOrigin` off qmlEngine(receiver); without one, only the qApp
// `logOriginScope` property attributes records.
using LogOriginResolver = QString (*)(const QObject* receiver);

// The record<->JS vocabulary, shared by history(), LogCore::inject() and any
// backend that hands a record to a script (CallbackBackend). The map shape is
// history()'s: {level,category,file,line,time,msg}. `logTypeFromLabel` accepts
// the same tokens LogFilter does ("dbg"/"inf"/"wrn"/"err" + long forms) so a
// record can round-trip through JSON and back (the tui-remote log channel).
QString logLevelLabel(QtMsgType t);
QtMsgType logTypeFromLabel(const QString& s, QtMsgType fallback = QtDebugMsg);
QVariantMap logRecordToMap(const LogRecord& r);
LogRecord logRecordFromMap(const QVariantMap& m);

// LogCore — the process-global dispatch state, living ENTIRELY inside
// libqorelog.so (one copy). This is the §2.1 static-lib win: the emission plane
// is libQt6Core.so (which every .so already links), and Qt's one-per-process
// message-handler slot is the dispatch rendezvous — so no other lib needs to
// link or symbol-reference LogCore. The `Log` QML singleton (constructed when
// qorejs aliases it to a JS global, or when any host does `import Log`) calls
// installOnce() in its ctor.
//
// The handler appends every record to a history ring (the LogView / on-exit-
// dump hub) and chains SYNCHRONOUSLY to the previous handler, which does the
// real stdout/stderr write. NON-deferred backends (FileBackend) also fire
// synchronously in the handler. DEFERRED backends (LogView, network — plan
// §6.5) instead drain on the MAIN thread via flushDeferred, marshaled by a
// coalesced queued invoke so a mid-frame or cross-thread (Worker) log never
// touches the terminal. `logged()` fires after each main-thread drain — the
// change signal a LogView binds to. Exit paths drain synchronously via
// aboutToQuit (Critical is already on stderr through the chain, so a hard-exit
// loses at most deferred UI/network records — plan constraint §6.5).
//
// LogCore is a QObject so it can own the `logged()` signal and be the target of
// the queued flush invoke; it lives on the thread that first constructs it
// (the host/main thread — `import Log` runs during engine setup).
class LogCore : public QObject {
    Q_OBJECT
public:
    static LogCore* instance();

    // Install the message handler once (idempotent). Chains to whatever handler
    // is currently installed — qorejs's scriptMessageHandler, qoreml's, or (when
    // a Tui InlineRegion is up) its capture handler layered on top of us.
    static void installOnce();

    // Returns — creating on first use — the QLoggingCategory for `name`, owned
    // by the registry for process lifetime (never deleted: a category
    // referenced by Qt's global list or a pending emit is UAF if freed — spike
    // #3 #1). Usable directly with the Qt macros: `qCInfo(core->category("net"))`.
    // Thread-safe. The JS-facing Logger wraps one of these (Log QML module).
    QLoggingCategory& category(const QString& name);

    // Merge `line` ("k=v;k=v", QT_LOGGING_RULES style) into the accumulated
    // rule set, then apply via QLoggingCategory::setFilterRules. Qt's
    // setFilterRules REPLACES rather than stacks (spike #3 #5), so the
    // accumulation lives here; a key repeated in `line` overwrites its prior
    // value. Affects categories created before AND after the rule (spike #3 #3).
    void setRules(const QString& line);

    // Snapshot of the history ring as a list of {level,category,file,line,
    // time,msg} objects — the data source for the future LogView, the on-exit
    // dump, and a testable probe for file-inference. A snapshot, not a live
    // model: there is no change notification yet (that comes with the
    // backend/LogView slice).
    QVariantList history();

    // Inject a record that did NOT come from Qt's emission plane — one received
    // from ANOTHER process (the `--remote-state` device log channel,
    // plans/tui-remote.md §6.4). It enters the dispatch plane at exactly the
    // point handler() does: ring append, stderr chain (unless muted),
    // synchronous fan-out, deferred flush — so an injected record is
    // indistinguishable downstream (history/LogView/backends).
    //
    // It deliberately does NOT re-emit through qCDebug/QLoggingCategory: a
    // remote record already passed the DEVICE's source gate, so re-emitting
    // would need a local category named after the remote's, re-enter the
    // handler, and let the local source gate silently drop what the device
    // chose to send. Per-backend filters remain the only local gate.
    // Main-thread only (JS callers); `timestampMs == 0` is stamped now.
    void inject(const LogRecord& r);

    // --- Additional backends (plan §5.2) ---
    // The implicit stderr sink is the chained host handler (unchanged). These
    // register ADDITIONAL sinks (file, future LogView/network), fanned out
    // synchronously in the handler after the chain. Each backend applies its
    // own per-category filter (LogBackend::accepts) before emitRecord.
    // Registering reparents the backend to m_backendOwner (process lifetime).
    void addBackend(LogBackend* b);

    // Unregister a backend and destroy it. The counterpart to addBackend for a
    // backend whose owner is TRANSIENT — a per-connection subscription on a
    // server, which must not accumulate one dead sink per client that ever
    // connected. Deletion waits for the fan-out: fanOut/flushNow iterate an
    // UNLOCKED snapshot, so a pointer removed here may still be dereferenced on
    // another thread. The backend is parked (m_retired) while any iteration is
    // live and deleteLater'd by the last one out — deleteLater alone would only
    // narrow that window. Registering is what took ownership, so
    // removing is what gives it up — a caller must not delete the backend
    // itself. Unknown/null backend is a no-op.
    void removeBackend(LogBackend* b);

    // Factory for a FileBackend bound to `path` (opened append); the caller
    // owns the returned pointer via m_backendOwner and registers it with
    // addBackend. Exposed to JS/QML as Log.fileBackend(path).
    LogBackend* fileBackend(const QString& path);

    // Snapshot of the ring as records (a C++ consumer — LogView — pulls this on
    // `logged()`; JS/QML use the QVariantList history()). Copied under the ring
    // mutex; safe to read on the main thread.
    QVector<LogRecord> snapshot();

    // --- Per-session attribution (plans/tui-remote.md §6.4) ------------------
    // Off by default: every record's `origin` stays empty and nothing below
    // runs, so a single-engine host pays nothing. A multi-engine host (qorejs
    // `--serve`, one Session per client) turns it on and stamps each record with
    // the session it came from, so a per-peer backend can filter on it
    // (LogBackend::setOriginFilter).
    //
    // The value is discovered WITHOUT any symbol shared with the host: an origin
    // is a plain dynamic property, so nothing needs to link this plugin.
    //   1. a qApp property `logOriginScope`, set by the host for the duration of
    //      a DIRECT call into a session (JsSession::load/evaluate/invoke/…) —
    //      such a record is emitted inside the host's own call frame, where
    //      there is no event to scope it;
    //   2. otherwise the origin of the event currently being delivered: a qApp
    //      event filter asks the origin resolver (setOriginResolver) for the
    //      receiver's session — with the Log QML module, `logOrigin` off
    //      qmlEngine(receiver), i.e. the session engine the receiving object
    //      belongs to. That is what covers
    //      ASYNC records — a document's Timer, signal handler or promise
    //      callback has no host frame at all.
    //
    // Two honest limits. (a) The event origin is STICKY: it is set per delivery
    // and reads back until the next one, so a record emitted outside any
    // delivery carries the last event's origin. Deliveries to host-owned objects
    // resolve to an EMPTY origin (they clear it), so the stickiness under-
    // attributes rather than leaking across sessions. (b) A record emitted by a
    // session document during an event delivered to a HOST-owned object (a
    // socket's readyRead driving a session's Screen) is attributed to the host,
    // i.e. dropped by a per-peer filter — again lossy, not leaky.
    void setTrackOrigins(bool on);
    static bool trackingOrigins();

    // Install the receiver→origin resolver used by the event filter above.
    // Process-global; the last call wins, nullptr removes it. Safe to call
    // before or after setTrackOrigins.
    static void setOriginResolver(LogOriginResolver fn);

    // The origin a record logged right now would carry (the resolution above).
    // Empty when tracking is off. Called on the emitting thread.
    static QString currentOrigin();

    // Mute/unmute the implicit stderr chain (the previously-installed handler).
    // When muted, records still reach the ring / backends / LogView but NOT the
    // terminal — an app showing a fullscreen LogView mutes so raw stderr writes
    // don't corrupt the alt-screen (plan §7). Off by default (byte-identical
    // host output). Read on the emitting thread, set on the main thread → atomic.
    void setMuteChain(bool m) { m_muteChain.storeRelease(m ? 1 : 0); }
    bool chainMuted() const { return m_muteChain.loadRelaxed() != 0; }

    // Synchronous drain of all pending records to deferred backends + `logged()`
    // emit. Runs on the main thread (aboutToQuit, or invoked by flushDeferred).
    // Public so the host can force a drain on an exit path Qt's aboutToQuit
    // doesn't cover (the hard-exit sentinel).
    void flushNow();

signals:
    // Emitted on the MAIN thread after a drain moved the flush cursor — the
    // change notification a LogView (or any QML consumer) binds to. Coalesced:
    // one emit per event-loop turn regardless of how many records arrived.
    void logged();

private:
    explicit LogCore(QObject* parent = nullptr);

    // Main-thread slot: the target of the coalesced queued invoke posted from
    // append(). Clears the coalescing flag, then flushNow().
    Q_INVOKABLE void flushDeferred();

    static void handler(QtMsgType type, const QMessageLogContext& ctx,
                        const QString& msg);
    void append(const LogRecord& r);        // mutex-guarded ring append (called from handler)
    void fanOut(const LogRecord& r);        // sync fan-out to additional backends (handler)

    // Snapshot the backend list and mark an iteration as ACTIVE, so a concurrent
    // removeBackend() defers its delete until every snapshot holding the pointer
    // has been dropped. Every beginFanOut() must be matched by an endFanOut().
    QVector<LogBackend*> beginFanOut();
    void endFanOut();
    QLoggingCategory* acquireCategory(const QString& name);  // call with m_registryMutex held

    // File→category inference (plan §3.2): when a record arrives in Qt's QML
    // default category ("qml") with a local file:// URL, relabel it to the
    // file's basename (net.qml → "net"). Memoized per file. This is a DISPLAY
    // relabel only — the level gate already fired pre-handler on "qml", so this
    // gives organization, not per-file gating (declare a LoggingCategory for
    // that). C++ qC* and explicit LoggingCategory calls carry their real
    // category and pass through unchanged; JS-mode console.* ("default") has no
    // usable file (quirk #35 — only QML populates context.file) and is left
    // alone. qrc:/http URLs carry no filesystem name → stay "qml".
    QString inferCategory(const QString& cat, const QString& file);

    // The registry/rule state is process-global (LogCore is one static). The
    // hot path (handler → append) runs on the emitting thread, but the cold
    // path (category()/setRules(), e.g. a worker doing `import Log`) can also
    // run off the host thread, so guard the QHash/QStringList mutations.
    QMutex m_registryMutex;
    QList<QByteArray> m_ownedCategoryNames;      // UTF-8 bytes outliving each QLoggingCategory
    QHash<QString, QLoggingCategory*> m_categories;  // registry-owned (never freed)

    QMutex m_ringMutex;
    QVector<LogRecord> m_ring;
    QHash<QString, QString> m_fileCategory;  // file-URL → inferred category (m_ringMutex)
    static constexpr int kRingCapacity = 4096;

    // Deferred-flush cursor. Both are ABSOLUTE monotonic counts (not ring
    // indices — the ring evicts from the front at capacity, shifting indices).
    // Pending = m_totalAppended - m_flushedTotal; the pending records are the
    // tail of m_ring (never evicted before a drain, which runs every loop turn).
    qint64 m_totalAppended = 0;              // records ever appended (m_ringMutex)
    qint64 m_flushedTotal  = 0;              // records drained to deferred backends (m_ringMutex)
    QAtomicInt m_flushScheduled{0};          // coalesces the queued flush invoke (any thread)
    QAtomicInt m_muteChain{0};               // suppress the stderr chain (fullscreen LogView, §7)

    QObject m_backendOwner;                  // parents LogBackend instances (process lifetime)
    QMutex m_backendMutex;                   // guards m_backends (addBackend vs handler fan-out)
    QVector<LogBackend*> m_backends;         // additional sinks (m_backendMutex)
    // A fan-out iterates an UNLOCKED snapshot (emitRecord may block, and a
    // backend that logs would recurse on the mutex), so a pointer removed
    // mid-iteration is still being dereferenced on another thread. Count the
    // live iterations and park removals until the last one leaves — deleteLater
    // alone only narrows that window, it does not close it.
    int m_fanOutDepth = 0;                   // active snapshot iterations (m_backendMutex)
    QVector<LogBackend*> m_retired;          // removed while iterating (m_backendMutex)

    QStringList m_rules;                         // accumulated "key=value" entries (m_registryMutex)

    static QtMessageHandler s_prev;              // handler chained to (if any)
    static bool s_installed;                     // installOnce guard

    QObject* m_originFilter = nullptr;           // qApp event filter (setTrackOrigins)
};

} // namespace QoreLog
