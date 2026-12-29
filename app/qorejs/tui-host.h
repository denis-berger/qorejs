#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>
#include <QVariantMap>

class QQmlEngine;

// The global `tui` of the Tui REPL (plans/done/019-tui-from-repl.md): a modal TUI from the prompt.
//
//     tui.open("picker.qml", {db: myDb}).then(function (r) { ... })
//
// open() runs within Repl::evaluate() and cannot wait. It returns a promise and emits
// modalRequested() queued, so that the front-end changes its QML tree only when the evaluation is
// done. The front-end settles the promise with settle() or fail().
//
// Hosts of Repl without a TUI do not install it: `typeof tui === "undefined"`.
class TuiHost : public QObject {
    Q_OBJECT

public:
    explicit TuiHost(QQmlEngine& engine, QObject* parent = nullptr);

    // False, with a warning, if it cannot be made.
    static bool install(QQmlEngine& engine);

    // `props`: initial properties. Rejects at once if a modal is open or nothing is found at `url`.
    Q_INVOKABLE QJSValue open(const QString& url, const QJSValue& props);
    Q_INVOKABLE QJSValue open(const QString& url);   // V4 has no default args

    // Closes a modal that does not end by itself, and rejects its promise.
    Q_INVOKABLE void close();

    Q_INVOKABLE bool busy() const { return m_busy; }

    // --- front-end callbacks ---
    Q_INVOKABLE void settle(const QVariant& result);
    Q_INVOKABLE void fail(const QString& message);

    // For the promise made in the constructor, not for scripts.
    Q_INVOKABLE void request(const QString& url, const QJSValue& props,
                             const QJSValue& resolve, const QJSValue& reject);

signals:
    // Both are emitted queued, see above.
    void modalRequested(const QString& url, const QVariantMap& props);
    void modalCloseRequested();

private:
    // A URL or an absolute path as it is, else a file in the working directory, else one on the
    // engine's import paths. Empty: not found.
    QString resolveUrl(const QString& name) const;

    void settleWith(QJSValue& fn, const QJSValue& arg);

    QQmlEngine& m_engine;
    QJSValue    m_promiseFactory;   // (h, url, props) -> Promise
    QJSValue    m_resolve;
    QJSValue    m_reject;
    bool        m_busy = false;
};
