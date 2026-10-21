#pragma once

#include <QObject>
#include <QJSValue>

class QLoggingCategory;

// A per-category logger returned by `Log.get(name)` (JS) / the `Log` singleton
// (QML). Each level method gates on the backing QLoggingCategory — when the
// category is below the level, no formatting or I/O happens, and for the lazy
// form (first arg a callable) the thunk is never invoked. On pass, the record
// flows through Qt's normal categorized-logging path, so the installed message
// handler sees `context.category = <name>` (spike #3 #2 — populated independent
// of QT_MESSAGELOGCONTEXT, so this works under stock qorejs/qoreml with no
// rebuild).
//
// Varargs: Q_INVOKABLE can't take C ellipses, so each level carries trailing
// QJSValue default params that moc expands into an overload set (quirk #11 —
// arity pinned by tests/test-log.sh). Up to four leading args are joined
// space-separated via QJSValue::toString (matches QML console.*'s stringify,
// spike #2). For more args, build the message in JS.
//
// Lazy form: if the FIRST arg is callable, it is invoked only after the gate
// passes and its return becomes the message — a string, or an array whose
// elements are joined (plan §6.1). One type-sniffed method per level — no
// separate `DBGL`.
class Logger : public QObject {
    Q_OBJECT
public:
    explicit Logger(QLoggingCategory* cat, QObject* parent = nullptr);

    // Returns — creating and caching — the logger for `name`, wrapping the
    // core's process-lifetime category (LogCore::category). The cache is
    // process-global like the core; loggers are never freed and unparented
    // (see forName). Thread affinity is the creating thread: creating loggers
    // is expected on the host thread — a worker that reaches here gets a
    // correctly-serialized insert but a QObject living on the worker thread.
    static Logger* forName(const QString& name);

    Q_INVOKABLE void dbg(const QJSValue& a, const QJSValue& b = {},
                         const QJSValue& c = {}, const QJSValue& d = {});
    Q_INVOKABLE void inf(const QJSValue& a, const QJSValue& b = {},
                         const QJSValue& c = {}, const QJSValue& d = {});
    Q_INVOKABLE void wrn(const QJSValue& a, const QJSValue& b = {},
                         const QJSValue& c = {}, const QJSValue& d = {});
    Q_INVOKABLE void err(const QJSValue& a, const QJSValue& b = {},
                         const QJSValue& c = {}, const QJSValue& d = {});

    // Hexdump a byte buffer at a chosen level (Zephyr `LOG_HEXDUMP_*` analog):
    // `log.hexdump("frame", buf, "dbg")` → a canonical 16-byte/line dump
    // (offset | hex | ASCII gutter). Gated like the level methods: when the
    // category is below `level`, NOTHING is formatted — the buffer is not even
    // read (the deferred-formatting win, §6.1). `level` is "dbg"/"inf"/"wrn"/
    // "err" (default "dbg" — a byte dump is diagnostic). `buf` accepts a JS
    // Array / Uint8Array (numeric length + index), an ArrayBuffer (qorejs's
    // QByteArray type — bridged back via toVariant when Qt cooperates), or a
    // string (UTF-8 bytes).
    Q_INVOKABLE void hexdump(const QString& label, const QJSValue& buf,
                             const QString& level = {});

private:
    // Gate then emit at `type`; `enabled` is the category's level predicate
    // (checked here so the lazy thunk in joinArgs() is skipped when gated).
    void emitAt(QtMsgType type, bool enabled, const QJSValue& a,
                const QJSValue& b, const QJSValue& c, const QJSValue& d);
    static QString joinArgs(const QJSValue& a, const QJSValue& b,
                            const QJSValue& c, const QJSValue& d);

    QLoggingCategory* m_cat;
};
