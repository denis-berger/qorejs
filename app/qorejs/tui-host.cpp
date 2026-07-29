#include "tui-host.h"

#include <QDir>
#include <QFileInfo>
#include <QMetaMethod>
#include <QQmlEngine>
#include <QTextStream>
#include <QTimer>
#include <QUrl>

// -----------------------------------------------------------------------------

TuiHost::TuiHost(QQmlEngine& engine, QObject* parent)
    : QObject(parent), m_engine(engine)
{
    // No C++ in this tree constructs a QJSValue promise directly; the one
    // precedent for holding resolve/reject across event-loop turns is the
    // QHostInfo shim in lib/qt-bindings/network/network-entrypoint.cpp. Same
    // shape here — JS builds the Promise, C++ keeps the two functions. This
    // also keeps QJSValue off the signal parameters (there is no in-tree
    // precedent for a queued QJSValue argument).
    m_promiseFactory = m_engine.evaluate(QStringLiteral(R"JS(
        (function (h, url, props) {
            return new Promise(function (res, rej) { h.request(url, props, res, rej); });
        })
    )JS"));
}

// -----------------------------------------------------------------------------

bool TuiHost::install(QQmlEngine& engine)
{
    auto* host = new TuiHost(engine, &engine);
    if (host->m_promiseFactory.isError()) {
        QTextStream(stderr) << "qorejs: tui host shim failed: "
                            << host->m_promiseFactory.toString() << "\n";
        delete host;
        return false;
    }
    QQmlEngine::setObjectOwnership(host, QQmlEngine::CppOwnership);
    engine.globalObject().setProperty(QStringLiteral("tui"), engine.newQObject(host));
    return true;
}

// -----------------------------------------------------------------------------

QJSValue TuiHost::open(const QString& url, const QJSValue& props)
{
    return m_promiseFactory.call({ m_engine.newQObject(this), QJSValue(url), props });
}

QJSValue TuiHost::open(const QString& url)
{
    return open(url, QJSValue());
}

// -----------------------------------------------------------------------------

void TuiHost::request(const QString& url, const QJSValue& props,
                      const QJSValue& resolve, const QJSValue& reject)
{
    QJSValue rej = reject;   // call() is non-const

    if (m_busy) {
        // Nesting is deliberately unsupported: one prompt, one modal. Rejecting
        // (rather than queueing) keeps the caller's failure immediate and lets
        // a stack be added later without breaking anyone.
        settleWith(rej, m_engine.toScriptValue(
            QStringLiteral("tui.open: a modal is already open")));
        return;
    }

    const QString resolved = resolveUrl(url);
    if (resolved.isEmpty()) {
        settleWith(rej, m_engine.toScriptValue(
            QStringLiteral("tui.open: component not found: %1").arg(url)));
        return;
    }

    m_resolve = resolve;
    m_reject  = reject;
    m_busy    = true;

    const QVariantMap p = props.isObject() ? props.toVariant().toMap() : QVariantMap();
    // Queued: request() runs inside Repl::evaluate, inside the front-end's
    // submit handler. The front-end must not mutate the QML tree (hide the
    // prompt, add a child) until that has unwound. Same idiom as
    // TuiPopup::componentComplete's deferred open.
    QMetaObject::invokeMethod(this, [this, resolved, p] {
        // Nothing listening means no front-end can ever settle this promise, and
        // m_busy would wedge `tui` for the rest of the session.
        if (!isSignalConnected(QMetaMethod::fromSignal(&TuiHost::modalRequested))) {
            fail(QStringLiteral("tui.open: no TUI front-end is listening"));
            return;
        }
        emit modalRequested(resolved, p);
    }, Qt::QueuedConnection);
}

// -----------------------------------------------------------------------------

void TuiHost::close()
{
    if (!m_busy)
        return;
    QMetaObject::invokeMethod(this, [this] {
        emit modalCloseRequested();
    }, Qt::QueuedConnection);
}

// -----------------------------------------------------------------------------

void TuiHost::settle(const QVariant& result)
{
    if (!m_busy)
        return;
    m_busy = false;
    QJSValue res = m_resolve;
    m_resolve = QJSValue();
    m_reject  = QJSValue();
    settleWith(res, m_engine.toScriptValue(result));
}

// -----------------------------------------------------------------------------

void TuiHost::fail(const QString& message)
{
    if (!m_busy)
        return;
    m_busy = false;
    QJSValue rej = m_reject;
    m_resolve = QJSValue();
    m_reject  = QJSValue();
    settleWith(rej, m_engine.toScriptValue(message));
}

// -----------------------------------------------------------------------------

void TuiHost::settleWith(QJSValue& fn, const QJSValue& arg)
{
    if (fn.isCallable())
        fn.call({ arg });
}

// -----------------------------------------------------------------------------

QString TuiHost::resolveUrl(const QString& name) const
{
    if (name.isEmpty())
        return QString();

    // An explicit URL or an absolute path is taken verbatim.
    if (name.startsWith(QLatin1String("qrc:")) || name.startsWith(QLatin1String(":/")) ||
        name.startsWith(QLatin1String("file:")))
        return name;
    if (QDir::isAbsolutePath(name))
        return QFileInfo::exists(name) ? QUrl::fromLocalFile(name).toString() : QString();

    // A bare name means the working directory first — at a REPL prompt there is
    // no __filename to anchor a relative path, so the shell's notion of "here"
    // is the least surprising one.
    const QString cwd = QDir::current().absoluteFilePath(name);
    if (QFileInfo::exists(cwd))
        return QUrl::fromLocalFile(cwd).toString();

    // Then the engine's QML import paths, so an installed component resolves
    // by name the way a module would.
    for (const QString& dir : m_engine.importPathList()) {
        const QString cand = QDir(dir).absoluteFilePath(name);
        if (QFileInfo::exists(cand))
            return QUrl::fromLocalFile(cand).toString();
    }
    return QString();
}
