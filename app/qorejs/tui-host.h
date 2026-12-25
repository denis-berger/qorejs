#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>
#include <QVariantMap>

class QQmlEngine;

// TuiHost — the `tui` JS global, installed ONLY by the Tui REPL front-end
// (runReplTui). It is the seam for "launch a modal TUI from a REPL line"
// (plans/done/019-tui-from-repl.md): a submitted line calls
//
//     tui.open("picker.qml", {db: myDb}).then(function (r) { ... })
//
// and gets a Promise back. Repl::evaluate runs SYNCHRONOUSLY inside the
// front-end's submit handler, so open() cannot block waiting for the modal —
// it stores resolve/reject, returns immediately, and emits modalRequested over
// a QUEUED connection so the front-end swaps its prompt only once the submit
// handler (and the whole evaluate) has unwound and the QML tree is safe to
// mutate. The front-end settles the promise via settle()/fail().
//
// Deliberately NOT part of the Repl core: Repl is I/O-agnostic and hosted by
// cooked mode, telnet and console-server front-ends that have no TUI. Those
// hosts install nothing, so `typeof tui === "undefined"` is the feature-detect.
class TuiHost : public QObject {
    Q_OBJECT

public:
    explicit TuiHost(QQmlEngine& engine, QObject* parent = nullptr);

    // Install the `tui` global on the engine. Returns false (and warns) if the
    // JS shim that wraps request() in a Promise fails to compile.
    static bool install(QQmlEngine& engine);

    // The JS-facing entry point. `props` is applied as the component's initial
    // properties. Returns a Promise; rejects immediately when a modal is
    // already live (nesting is not supported) or the URL does not resolve.
    Q_INVOKABLE QJSValue open(const QString& url, const QJSValue& props);
    Q_INVOKABLE QJSValue open(const QString& url);   // V4 has no default args

    // Ask the front-end to tear down the live modal — the escape hatch for a
    // modal with no reachable `done` path. Rejects the pending promise.
    Q_INVOKABLE void close();

    Q_INVOKABLE bool busy() const { return m_busy; }

    // --- front-end callbacks ---
    Q_INVOKABLE void settle(const QVariant& result);
    Q_INVOKABLE void fail(const QString& message);

    // Called by the Promise shim; not meant for direct use from a script.
    Q_INVOKABLE void request(const QString& url, const QJSValue& props,
                             const QJSValue& resolve, const QJSValue& reject);

signals:
    // Both are emitted QUEUED — see the class comment.
    void modalRequested(const QString& url, const QVariantMap& props);
    void modalCloseRequested();

private:
    // Resolve a component name the way a shell argument resolves: an explicit
    // URL or absolute path passes through, then the working directory, then the
    // engine's QML import paths. Empty string = not found.
    QString resolveUrl(const QString& name) const;

    void settleWith(QJSValue& fn, const QJSValue& arg);

    QQmlEngine& m_engine;
    QJSValue    m_promiseFactory;   // (h, url, props) -> Promise
    QJSValue    m_resolve;
    QJSValue    m_reject;
    bool        m_busy = false;
};
