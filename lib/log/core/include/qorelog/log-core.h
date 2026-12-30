#pragma once

#include <QObject>
#include <QAtomicInt>
#include <QDeadlineTimer>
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

// Only a QML console.* has file and line (quirk #35). `origin` is the session that logged, empty
// unless setTrackOrigins() is on. `via`: the backends that logged this while they handled another
// record, or about themselves. None of them gets it, or it would go round for ever. `seq` counts the
// records of the process, from 0.
struct LogRecord {
    QtMsgType type = QtDebugMsg;
    QString category;
    QString file;
    int line = 0;
    QString msg;
    qint64 timestampMs = 0;
    QString origin;
    QList<const LogBackend*> via;
    qint64 seq = -1;
};

// The session a receiver belongs to, empty for none. Runs before every event while origins are
// tracked: keep it cheap.
using LogOriginResolver = QString (*)(const QObject* receiver);

// Told when a caller gave `object` a value it cannot use.
using LogMisuseReporter = void (*)(const QObject* object, const QString& what);

// For history() and JSON: {level,category,file,line,time,msg[,seq][,origin]}. Levels are "dbg", "inf",
// "wrn" and "err".
QString logLevelLabel(QtMsgType t);
QtMsgType logTypeFromLabel(const QString& s, QtMsgType fallback = QtDebugMsg);
QVariantMap logRecordToMap(const LogRecord& r);
LogRecord logRecordFromMap(const QVariantMap& m);

// As text for files and the network, without the line break at the end:
//   [2026-12-24 18:30:00.000] [INF] [net] connected to hostA  @ net.qml:42
// `@ file:line` only if the record has them. Further lines of a message are indented, so that none
// looks like a record of its own.
QString logRecordToLine(const LogRecord& r);

// Dispatches what Qt's message handler gets: to the history ring, to the previous handler (stdout,
// stderr), then to the backends, to deferred() ones from the event loop. There must be one per
// process, hence libqorelog is a shared library.
class LogCore : public QObject {
    Q_OBJECT
public:
    static LogCore* instance();

    // Idempotent. Chains to the handler installed at that moment.
    static void installOnce();

    // Made on first use, never freed: Qt keeps pointers to them. Thread-safe.
    QLoggingCategory& category(const QString& name);

    // "k=v;k=v" as in QT_LOGGING_RULES, added to the rules so far. The last one that matches wins; one
    // that is there already moves to the end. The environment variable beats them all.
    void setRules(const QString& line);

    // The ring as maps, from record number `from` on. Who has read up to number n asks for n + 1.
    QVariantList history(qint64 from = 0);

    // A record from outside, e.g. of another process. Main thread only. The rules of the categories do
    // not count, the filters of the backends do. timestampMs 0 becomes now. Control characters but tab
    // and line break become `?`: the text goes to the terminal here.
    void inject(const LogRecord& r);

    // Takes ownership, until removeBackend() or for good. Work at the end belongs in finish(), the
    // destructor does not run then. From another thread the backend moves to the main one.
    void addBackend(LogBackend* b);

    // Unregisters and deletes, also while another thread uses it; nothing for one that is not
    // registered. Never delete a registered one yourself.
    void removeBackend(LogBackend* b);

    // Not registered yet — call addBackend.
    LogBackend* fileBackend(const QString& path);

    QVector<LogRecord> snapshot();

    // For hosts with several engines: which session logged a record. That is
    //   1. the property `logOriginScope` of qApp, which the host sets around a direct call into one;
    //   2. else that of the object the current event goes to, see LogOriginResolver: this covers
    //      timers and signals.
    // The second stays until the next event, and one to an object of the host clears it. So a record
    // may be taken for the host's, but never for that of another session.
    void setTrackOrigins(bool on);
    static bool trackingOrigins();

    // Last call wins; nullptr removes.
    static void setOriginResolver(LogOriginResolver fn);

    // Of a record logged now, on this thread.
    static QString currentOrigin();

    // Without a reporter it is a warning; the QML module installs one that throws.
    static void setMisuseReporter(LogMisuseReporter fn);
    static void misuse(const QObject* object, const QString& what);

    // For fullscreen UIs: the previous handler gets nothing, the ring and the backends go on.
    void setMuteChain(bool m) { m_muteChain.storeRelease(m ? 1 : 0); }
    bool chainMuted() const { return m_muteChain.loadRelaxed() != 0; }

    // Drain deferred backends now. Main thread.
    void flushNow();

    // The end of the process: drains, and gives the backends a second in all to send what they have.
    // Runs on aboutToQuit, and in ~QCoreApplication for what comes later or without an event loop.
    void finish();

signals:
    // After a drain, at most once per event-loop turn. Main thread.
    void logged();

private:
    friend class LogBackend;
    explicit LogCore(QObject* parent = nullptr);

    Q_INVOKABLE void flushDeferred();

    static void handler(QtMsgType type, const QMessageLogContext& ctx,
                        const QString& msg);
    // Without the previous handler, see installOnce().
    static void recordOnly(QtMsgType type, const QMessageLogContext& ctx,
                           const QString& msg);
    void handle(QtMsgType type, const QMessageLogContext& ctx, const QString& msg, bool chain);
    static LogRecord recordOf(QtMsgType type, const QMessageLogContext& ctx,
                              const QString& msg);
    static void warnFrom(const LogBackend* b, const QString& what);
    void append(LogRecord& r);               // numbers it
    void fanOut(const LogRecord& r);
    void deliver(LogBackend* b, const LogRecord& r);
    void scheduleFlush();
    void finishBackends();

    // The backends, and a count of who uses them: removeBackend() leaves the deleting to the last one.
    // Always both.
    QVector<LogBackend*> beginFanOut();
    void endFanOut();
    QLoggingCategory* acquireCategory(const QString& name);  // m_registryMutex held

    // For a QML console.* in a local file the name of that (net.qml: "net"). For display only, Qt has
    // decided by "qml" whether there is a record.
    QString inferCategory(const QString& cat, const QString& file);

    QMutex m_registryMutex;
    QList<QByteArray> m_ownedCategoryNames;      // see acquireCategory()
    QHash<QString, QLoggingCategory*> m_categories;

    QMutex m_ringMutex;
    QVector<LogRecord> m_ring;
    QHash<QString, QString> m_fileCategory;  // file URL → inferred category
    static constexpr int kRingCapacity = 4096;

    // Counted from the start, an index would shift. The end of the ring is what is not flushed yet.
    qint64 m_totalAppended = 0;
    qint64 m_flushedTotal  = 0;
    QAtomicInt m_flushScheduled{0};
    QAtomicInt m_muteChain{0};

    QObject m_backendOwner;
    QMutex m_backendMutex;
    QVector<LogBackend*> m_backends;
    int m_fanOutDepth = 0;
    QVector<LogBackend*> m_retired;          // removed mid-fan-out, deleted by the last one out

    QStringList m_rules;                     // "k=v", in the order they apply
    static constexpr int kFinishMs = 1000;
    QDeadlineTimer m_finishBy{QDeadlineTimer::Forever};   // until finish()

    static QtMessageHandler s_prev;
    static bool s_installed;

    QObject* m_originFilter = nullptr;
};

} // namespace QoreLog
