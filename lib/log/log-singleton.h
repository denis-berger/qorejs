#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration>

// `Log` — the QML singleton face over LogCore (the dispatch state lives in the
// plugin .so, reached via this object). Constructing the singleton (which Qt
// does on first access — when qorejs aliases it to a bare JS global, or when any
// host writes `import Log`) installs the message handler once as a side effect.
//
// Host-portable: pure QtCore+Qml, zero qore-core, so any QML host (qml, qoreml,
// qorejs) can `import Log`. In JS mode qorejs additionally exposes the SAME
// instance as the bare `Log` global (one backing object, two seams — same
// pattern as the Qore singletons).
class LogCore;

class LogSingleton : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Log)
    QML_SINGLETON

    // The session this engine belongs to, or empty in a plain single-engine host
    // (and empty whenever origin tracking is off, so it stays inert unless a host
    // opted in — see trackOrigins). A QML singleton is per-engine, so this reads
    // the origin of the engine the reader lives in: a served document asking for
    // `Log.origin` gets its OWN session's name, which is what lets LogView
    // default to showing only its own tenant's records. Set by the host before
    // the document loads (JsSession::setOrigin), hence CONSTANT.
    Q_PROPERTY(QString origin READ origin CONSTANT)

public:
    // Constructing installs LogCore's message handler (chains to the host's
    // current handler). Defined out-of-line: the body calls LogCore::installOnce
    // and so needs log-core.h, which moc/qmltyperegistration TUs don't include.
    explicit LogSingleton(QObject* parent = nullptr);

    // Returns (creating + caching) a per-category logger: `Log.get("net").inf(...)`.
    Q_INVOKABLE QObject* get(const QString& name);

    // Merge filter rules: `Log.setRules("net.info=false;db.debug=true")`.
    Q_INVOKABLE void setRules(const QString& line);

    // Snapshot of the history ring: `Log.history()` → [{level,category,file,
    // line,time,msg}, …]. The data source for the future LogView and a testable
    // probe for file-inference.
    Q_INVOKABLE QVariantList history();

    // Factory for a FileBackend bound to `path` (append mode). Returns a
    // LogBackend* (QObject* to JS) the caller configures then registers:
    //   const fb = Log.fileBackend("/var/log/app.log")
    //   fb.setFilter("net", "wrn")     // net category: warnings+ only
    //   Log.addBackend(fb)
    Q_INVOKABLE QObject* fileBackend(const QString& path);

    // Factory for a CallbackBackend: `fn` is called (main thread, one loop turn
    // late — see log-callback-backend.h) with each accepted record as a
    // {level,category,file,line,time,msg} object. Register like a file backend:
    //   const cb = Log.callbackBackend(rec => ws.send(JSON.stringify(rec)))
    //   cb.setFilter("default", "off")   // e.g. drop the host's own chatter
    //   Log.addBackend(cb)
    Q_INVOKABLE QObject* callbackBackend(const QJSValue& fn);

    // Inject a record that came from somewhere OTHER than this process's
    // emission plane — the inverse of callbackBackend, taking the same map
    // shape. `Log.inject(rec)` puts it in the ring / stderr chain / backends as
    // if it had been logged here (LogCore::inject). Used by the qorejs
    // `--remote-state` client to surface a device's log records locally
    // (plans/tui-remote.md §6.4); unknown/absent `level` → "dbg", absent `time`
    // → now.
    Q_INVOKABLE void inject(const QVariantMap& rec);

    // Register an additional backend (plan §5.2). The implicit stderr sink is
    // the chained host handler; this adds an extra sink (file, future LogView).
    // Takes ownership (process lifetime). Accepts any LogBackend instance.
    Q_INVOKABLE void addBackend(QObject* backend);

    // Unregister and destroy a backend added with addBackend. For a backend
    // whose owner is transient — a per-connection log subscription on a server,
    // which would otherwise accumulate one dead sink per client that ever
    // connected. Ownership went to the log core at addBackend, so this is the
    // only correct way to drop one; the JS handle is dangling afterwards.
    Q_INVOKABLE void removeBackend(QObject* backend);

    // Mute/unmute the implicit stderr chain. Off by default. An app showing a
    // fullscreen LogView calls `Log.muteChain(true)` so records reach the ring /
    // backends / LogView but not the terminal (a raw stderr write would corrupt
    // the alt-screen — plan §7). Unmute on teardown to restore normal output.
    Q_INVOKABLE void muteChain(bool m);

    // Turn per-session record attribution on (plans/tui-remote.md §6.4). Off by
    // default and only meaningful in a host running several engines — qorejs
    // `--serve`, one Session per client. With it on, every record carries the
    // `origin` of the session that emitted it (an `origin` key on the record
    // maps a backend hands to JS), and a per-peer backend narrows to its own
    // with `backend.setOriginFilter(id)`. The host names a session by setting
    // `session.origin`; see LogCore::setTrackOrigins for how the value is found
    // and for the two attribution limits (both lossy, neither leaky).
    Q_INVOKABLE void trackOrigins(bool on);

    QString origin() const;

signals:
    // Relays LogCore::logged — fired on the main thread after a deferred-flush
    // drain moved the cursor. A QML consumer (LogView, or a plain script)
    // connects `Log.onLogged` to react to new records; coalesced to one emit
    // per event-loop turn. See LogCore::flushNow.
    void logged();
};
