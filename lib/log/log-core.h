#pragma once

#include <QObject>
#include <QHash>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>

class QLoggingCategory;
class Logger;
class LogBackend;

// A captured record — the shape that flows through the dispatch plane. All
// fields come from QMessageLogContext: `category`/`file`/`line` are filled by
// Qt for QML console.* independent of QT_MESSAGELOGCONTEXT (quirk #35); C++
// qC* records carry the category name explicitly; JS Log.get().*() records
// carry the category but null file/line (no JS frame in QMessageLogContext).
// `timestampMs` is stamped in the handler (epoch ms) — a cheap clock read
// behind the source gate, paying for the ring (history/LogView) and backends
// (FileBackend) that want it.
struct LogRecord {
    QtMsgType type = QtDebugMsg;
    QString category;
    QString file;
    int line = 0;
    QString msg;
    qint64 timestampMs = 0;
};

// LogCore — the process-global dispatch state, living ENTIRELY inside the Log
// plugin .so (one copy). This is the §2.1 static-lib win: the emission plane
// is libQt6Core.so (which every .so already links), and Qt's one-per-process
// message-handler slot is the dispatch rendezvous — so no other lib needs to
// link or symbol-reference LogCore. The `Log` QML singleton (constructed when
// qorejs aliases it to a JS global, or when any host does `import Log`) calls
// installOnce() in its ctor.
//
// Slice 1 scope: the handler appends every record to a history ring (the
// future LogView / on-exit-dump hub) and chains SYNCHRONOUSLY to the previous
// handler, which does the real stdout/stderr write. Because the chain writes
// synchronously, output correctness does not depend on the event loop — so
// this slice needs neither the deferred-flush machinery nor exit-drain hooks
// (plan §6.5). Those return once a non-synchronous backend (LogView) exists.
class LogCore {
public:
    static LogCore* instance();

    // Install the message handler once (idempotent). Chains to whatever handler
    // is currently installed — qorejs's scriptMessageHandler, qoreml's, or (when
    // a Tui InlineRegion is up) its capture handler layered on top of us.
    static void installOnce();

    // Returns — creating and caching — a logger for `name`. The backing
    // QLoggingCategory is owned by the registry for process lifetime (never
    // deleted: a category referenced by Qt's global list or a pending emit is
    // UAF if freed — spike #3 #1).
    Logger* logger(const QString& name);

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

    // --- Additional backends (plan §5.2) ---
    // The implicit stderr sink is the chained host handler (unchanged). These
    // register ADDITIONAL sinks (file, future LogView/network), fanned out
    // synchronously in the handler after the chain. Each backend applies its
    // own per-category filter (LogBackend::accepts) before emitRecord.
    // Registering reparents the backend to m_backendOwner (process lifetime).
    void addBackend(LogBackend* b);

    // Factory for a FileBackend bound to `path` (opened append); the caller
    // owns the returned pointer via m_backendOwner and registers it with
    // addBackend. Exposed to JS/QML as Log.fileBackend(path).
    LogBackend* fileBackend(const QString& path);

private:
    LogCore();

    static void handler(QtMsgType type, const QMessageLogContext& ctx,
                        const QString& msg);
    void append(const LogRecord& r);        // mutex-guarded ring append (called from handler)
    void fanOut(const LogRecord& r);        // sync fan-out to additional backends (handler)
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
    // path (logger()/setRules(), e.g. a worker doing `import Log`) can also run
    // off the host thread, so guard the QHash/QStringList mutations. Note the
    // returned Logger is still parented to m_loggerOwner (host thread affinity):
    // creating loggers is expected on the host thread; a worker that reaches
    // here gets a correctly-serialized insert but a main-thread-owned QObject.
    QMutex m_registryMutex;
    QObject m_loggerOwner;                       // parents Logger instances
    QList<QByteArray> m_ownedCategoryNames;      // UTF-8 bytes outliving each QLoggingCategory
    QHash<QString, QLoggingCategory*> m_categories;  // registry-owned (never freed)
    QHash<QString, Logger*> m_loggers;           // cache of returned loggers

    QMutex m_ringMutex;
    QVector<LogRecord> m_ring;
    QHash<QString, QString> m_fileCategory;  // file-URL → inferred category (m_ringMutex)
    static constexpr int kRingCapacity = 4096;

    QObject m_backendOwner;                  // parents LogBackend instances (process lifetime)
    QMutex m_backendMutex;                   // guards m_backends (addBackend vs handler fan-out)
    QVector<LogBackend*> m_backends;         // additional sinks (m_backendMutex)

    QStringList m_rules;                         // accumulated "key=value" entries (m_registryMutex)

    static QtMessageHandler s_prev;              // handler chained to (if any)
    static bool s_installed;                     // installOnce guard
};
