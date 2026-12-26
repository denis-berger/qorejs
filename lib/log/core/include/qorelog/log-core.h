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

// file/line are set only for QML console.* records (quirk #35), not for C++
// qC* or JS Log.get() records. `origin` is the emitting session, empty unless
// LogCore::setTrackOrigins is on.
struct LogRecord {
    QtMsgType type = QtDebugMsg;
    QString category;
    QString file;
    int line = 0;
    QString msg;
    qint64 timestampMs = 0;
    QString origin;
};

// Maps a receiver to its session for origin tracking. Runs before every event
// delivery while tracking is on — keep it cheap. Empty = no session.
using LogOriginResolver = QString (*)(const QObject* receiver);

// Record ⇄ map ({level,category,file,line,time,msg}), for history() and
// round-tripping records through JSON. Labels: "dbg"/"inf"/"wrn"/"err".
QString logLevelLabel(QtMsgType t);
QtMsgType logTypeFromLabel(const QString& s, QtMsgType fallback = QtDebugMsg);
QVariantMap logRecordToMap(const LogRecord& r);
LogRecord logRecordFromMap(const QVariantMap& m);

// The process-global dispatcher, behind Qt's message handler. Each record goes
// to the history ring, then to the previous handler (stdout/stderr), then to
// backends: inline for normal ones, from the event loop for deferred() ones.
// Must stay one instance per process — hence libqorelog is a shared library.
class LogCore : public QObject {
    Q_OBJECT
public:
    static LogCore* instance();

    // Idempotent. Chains to the handler installed at that moment.
    static void installOnce();

    // Created on first use, never freed (Qt keeps raw pointers to categories).
    // Thread-safe.
    QLoggingCategory& category(const QString& name);

    // "k=v;k=v" in QT_LOGGING_RULES syntax, merged into the rules so far
    // (QLoggingCategory::setFilterRules alone replaces them).
    void setRules(const QString& line);

    // Ring as {level,category,file,line,time,msg} maps.
    QVariantList history();

    // Feed a record from outside Qt's logging (e.g. another process). Skips
    // the local category gate on purpose; backend filters still apply.
    // Main thread only; timestampMs == 0 is stamped now.
    void inject(const LogRecord& r);

    // Takes ownership: until removeBackend(), or as long as the process lives. What a
    // backend has to finish it does on aboutToQuit, its destructor does not run then.
    void addBackend(LogBackend* b);

    // Unregisters and deletes; safe while another thread is fanning out.
    // Unknown/null is a no-op. Never delete a registered backend yourself.
    void removeBackend(LogBackend* b);

    // Not registered yet — call addBackend.
    LogBackend* fileBackend(const QString& path);

    QVector<LogRecord> snapshot();

    // Per-session attribution for multi-engine hosts (off: zero cost). The
    // origin is, in order:
    //   1. qApp property `logOriginScope`, set by the host around direct calls
    //      into a session;
    //   2. else the session of the receiver of the event being delivered, via
    //      the origin resolver — this covers async records (timers, signals).
    // The event origin is sticky until the next delivery, and deliveries to
    // host objects clear it. Either way a misattributed record ends up as the
    // host's, never another session's.
    void setTrackOrigins(bool on);
    static bool trackingOrigins();

    // Last call wins; nullptr removes.
    static void setOriginResolver(LogOriginResolver fn);

    // Origin a record logged now would get. Called on the emitting thread.
    static QString currentOrigin();

    // Stop forwarding to the previous handler (fullscreen UIs); the ring and
    // backends still get every record.
    void setMuteChain(bool m) { m_muteChain.storeRelease(m ? 1 : 0); }
    bool chainMuted() const { return m_muteChain.loadRelaxed() != 0; }

    // Drain deferred backends now. Main thread. Runs on aboutToQuit; call it
    // on exit paths that bypass that.
    void flushNow();

signals:
    // After a drain, at most once per event-loop turn. Main thread.
    void logged();

private:
    explicit LogCore(QObject* parent = nullptr);

    Q_INVOKABLE void flushDeferred();

    static void handler(QtMsgType type, const QMessageLogContext& ctx,
                        const QString& msg);
    void append(const LogRecord& r);
    void fanOut(const LogRecord& r);

    // A snapshot plus an active-iteration count, so removeBackend() defers the
    // delete until no thread can still hold the pointer. Always pair them.
    QVector<LogBackend*> beginFanOut();
    void endFanOut();
    QLoggingCategory* acquireCategory(const QString& name);  // m_registryMutex held

    // A QML console.* record in category "qml" from a local file gets the
    // file's basename (net.qml → "net"). Display only — gating already
    // happened on "qml".
    QString inferCategory(const QString& cat, const QString& file);

    QMutex m_registryMutex;
    QList<QByteArray> m_ownedCategoryNames;      // QLoggingCategory keeps the char* (quirk #36)
    QHash<QString, QLoggingCategory*> m_categories;

    QMutex m_ringMutex;
    QVector<LogRecord> m_ring;
    QHash<QString, QString> m_fileCategory;  // file URL → inferred category
    static constexpr int kRingCapacity = 4096;

    // Absolute counts, not ring indices (eviction shifts indices). Pending
    // records are the ring's tail.
    qint64 m_totalAppended = 0;
    qint64 m_flushedTotal  = 0;
    QAtomicInt m_flushScheduled{0};
    QAtomicInt m_muteChain{0};

    QObject m_backendOwner;
    QMutex m_backendMutex;
    QVector<LogBackend*> m_backends;
    int m_fanOutDepth = 0;
    QVector<LogBackend*> m_retired;          // removed mid-fan-out, deleted by the last one out

    QStringList m_rules;

    static QtMessageHandler s_prev;
    static bool s_installed;

    QObject* m_originFilter = nullptr;
};

} // namespace QoreLog
