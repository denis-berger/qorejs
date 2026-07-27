#include "session.h"

#include "event-tracker.h"
#include "repl.h"
#include "require.h"

#include <QDir>
#include <QFileInfo>
#include <QJSEngine>
#include <QMetaMethod>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTimer>
#include <QUrl>

thread_local EventTracker* JsSession::s_tracker = nullptr;
thread_local int           JsSession::s_live    = 0;
thread_local int           JsSession::s_max     = 16;

// -----------------------------------------------------------------------------

namespace {

// Generic signal -> JS callback relay. A moc-less QObject whose only "slot" is
// the one virtual id past QObject's own methods: QMetaObject::connect() binds a
// signal of ANY signature to it, and qt_metacall unpacks the raw argument array
// against the signal's parameter metatypes. This is QQmlBoundSignal in
// miniature; it exists because the host must connect to a signal whose name is
// only known at runtime. Deliberately NOT Q_OBJECT — moc would generate its own
// qt_metacall over this override.
class SignalRelay : public QObject {
public:
    SignalRelay(QObject* sender, const QMetaMethod& sig, const QJSValue& cb,
                QJSEngine* hostEngine, QObject* parent)
        : QObject(parent), m_sig(sig), m_cb(cb), m_engine(hostEngine)
    {
        QMetaObject::connect(sender, sig.methodIndex(), this,
                             QObject::staticMetaObject.methodCount());
    }

    int qt_metacall(QMetaObject::Call call, int id, void** a) override
    {
        id = QObject::qt_metacall(call, id, a);
        if (id < 0 || call != QMetaObject::InvokeMetaMethod)
            return id;
        if (id == 0)
            fire(a);
        return id - 1;
    }

private:
    void fire(void** a)
    {
        QJSValueList args;
        for (int i = 0; i < m_sig.parameterCount(); ++i) {
            const QMetaType t = m_sig.parameterMetaType(i);
            args << m_engine->toScriptValue(QVariant(t, a[i + 1]));
        }
        // Signal handlers see ALL arguments (quirk #3).
        const QJSValue r = m_cb.call(args);
        if (r.isError()) {
            qWarning("Session: uncaught %s in '%s' handler: %s",
                     qPrintable(r.property("name").toString()),
                     m_sig.name().constData(),
                     qPrintable(r.property("message").toString()));
        }
    }

    QMetaMethod m_sig;
    QJSValue    m_cb;
    QJSEngine*  m_engine;
};

// Absolute path / file:// / qrc: / :/ -> a URL the session engine can load.
QUrl resolveDocumentUrl(const QString& urlOrPath)
{
    if (urlOrPath.startsWith(QLatin1String(":/")))
        return QUrl(QStringLiteral("qrc") + urlOrPath);
    const QUrl u(urlOrPath);
    if (!u.scheme().isEmpty())
        return u;
    return QUrl::fromLocalFile(QFileInfo(urlOrPath).absoluteFilePath());
}

} // namespace

// -----------------------------------------------------------------------------

JsSession::JsSession()
{
    if (!s_tracker) {
        m_error = QStringLiteral("Session requires a wired runtime "
                                 "(no EventTracker on this thread)");
        return;
    }
    if (s_live >= s_max) {
        // Not an exception: a server must be able to refuse a connection
        // gracefully rather than unwind its accept handler.
        m_error = QStringLiteral("session cap reached (%1 live)").arg(s_live);
        return;
    }

    m_engine = new QQmlEngine();

    RuntimeOptions opts;
    opts.installExitGlobal   = false;  // a session must not kill the host loop
    opts.installPosixSignals = false;  // the host owns SIGINT/SIGTERM
    m_runtime = installRuntimeOn(*m_engine, *s_tracker, opts);

    m_repl = new Repl(*m_engine, m_engine);

    // A live session is a long-lived actor (quirk #31): a purely declarative
    // document holds no async refcount, so without this a host with auto-quit
    // enabled would idle-quit out from under it.
    s_tracker->retain();
    m_retained = true;
    ++s_live;
}

JsSession::~JsSession()
{
    // GC path — or a destroy() whose deferred hop never ran (the singleShot is
    // bound to `this`, so our own deletion cancels it). No deferral is possible
    // here, but by construction we are no longer inside the session's emission.
    m_destroying = true;
    teardownNow();
}

// Delete the session's object graph. Safe to call twice.
void JsSession::teardownNow()
{
    if (!m_engine)
        return;
    delete m_root;
    delete m_component;
    delete m_engine;
    m_root = nullptr; m_component = nullptr; m_engine = nullptr;
    m_repl = nullptr;              // was parented to the engine
    m_runtime = Runtime{};
    if (m_retained) { s_tracker->release(); m_retained = false; }
    --s_live;
}

// -----------------------------------------------------------------------------

bool JsSession::compile(const QString& urlOrPath)
{
    if (!m_engine)
        return false;
    QQmlComponent probe(m_engine, resolveDocumentUrl(urlOrPath));
    if (probe.isError()) {
        m_error = probe.errorString();
        return false;
    }
    m_error.clear();
    return true;
}

bool JsSession::load(const QString& urlOrPath, const QVariantMap& props)
{
    if (!m_engine)
        return false;
    if (m_root) {
        m_error = QStringLiteral("session already loaded a document");
        return false;
    }

    const QUrl url = resolveDocumentUrl(urlOrPath);

    // Root module resolution at the document's directory, as for a top-level
    // script (installRuntimeOn ran before we knew the path).
    if (m_runtime.require && url.isLocalFile())
        m_runtime.require->setRootDir(QFileInfo(url.toLocalFile()).absolutePath());

    m_component = new QQmlComponent(m_engine, url);
    if (m_component->isError()) {
        m_error = m_component->errorString();
        delete m_component;
        m_component = nullptr;
        return false;
    }

    m_root = m_component->createWithInitialProperties(props);
    if (!m_root) {
        m_error = m_component->errorString();
        return false;
    }
    // Two engines, one object: the session engine's GC must not race our
    // explicit delete in destroy().
    QQmlEngine::setObjectOwnership(m_root, QQmlEngine::CppOwnership);
    m_error.clear();
    return true;
}

// -----------------------------------------------------------------------------
// Repl forwarders. Repl returns QJSValue built by the SESSION engine, which must
// never reach the host engine — toVariant() at the seam is the whole point.

QString JsSession::evaluate(const QString& src)
{
    return m_repl ? m_repl->evaluate(src) : QString();
}

QVariant JsSession::evaluateLogged(const QString& src)
{
    return m_repl ? m_repl->evaluateLogged(src).toVariant() : QVariant();
}

bool JsSession::isComplete(const QString& src)
{
    return m_repl ? m_repl->isComplete(src) : true;
}

QVariant JsSession::complete(const QString& text, int cursor)
{
    return m_repl ? m_repl->complete(text, cursor).toVariant() : QVariant();
}

QVariant JsSession::signature(const QString& text, int cursor)
{
    return m_repl ? m_repl->signature(text, cursor).toVariant() : QVariant();
}

// -----------------------------------------------------------------------------

QVariant JsSession::get(const QString& prop)
{
    if (!m_root) {
        m_error = QStringLiteral("no document loaded");
        return {};
    }
    return m_root->property(prop.toUtf8().constData());
}

bool JsSession::set(const QString& prop, const QVariant& value)
{
    if (!m_root) {
        m_error = QStringLiteral("no document loaded");
        return false;
    }
    if (!m_root->setProperty(prop.toUtf8().constData(), value)) {
        m_error = QStringLiteral("no such property: %1").arg(prop);
        return false;
    }
    return true;
}

QVariant JsSession::invoke(const QString& method, const QVariantList& args)
{
    if (!m_root) {
        m_error = QStringLiteral("no document loaded");
        return {};
    }
    if (args.size() > 8) {
        m_error = QStringLiteral("invoke() takes at most 8 arguments");
        return {};
    }

    const QByteArray want = method.toUtf8();
    const QMetaObject* mo = m_root->metaObject();
    QMetaMethod m;
    // Walk backwards: a QML-declared function shadows an inherited same-name one.
    for (int i = mo->methodCount() - 1; i >= 0; --i) {
        const QMetaMethod c = mo->method(i);
        if (c.methodType() == QMetaMethod::Signal)
            continue;
        if (c.name() != want || c.parameterCount() != args.size())
            continue;
        m = c;
        break;
    }
    if (!m.isValid()) {
        m_error = QStringLiteral("no such method: %1/%2").arg(method).arg(args.size());
        return {};
    }

    // Coerce to the declared parameter types; `held` owns the storage the
    // QGenericArguments point at, so it must outlive the invoke() call.
    QVariantList held = args;
    QGenericArgument ga[8];
    for (int i = 0; i < held.size(); ++i) {
        const QMetaType t = m.parameterMetaType(i);
        if (t.id() == QMetaType::QVariant) {
            ga[i] = QGenericArgument("QVariant", &held[i]);
        } else {
            if (held[i].metaType() != t && !held[i].convert(t)) {
                m_error = QStringLiteral("argument %1 is not convertible to %2")
                              .arg(i).arg(QString::fromLatin1(t.name()));
                return {};
            }
            ga[i] = QGenericArgument(t.name(), const_cast<void*>(held.at(i).constData()));
        }
    }

    const QMetaType rt = m.returnMetaType();
    QVariant ret;
    QGenericReturnArgument gr;
    if (rt.id() == QMetaType::QVariant) {
        gr = QGenericReturnArgument("QVariant", &ret);
    } else if (rt.id() != QMetaType::Void && rt.isValid()) {
        ret = QVariant(rt);
        gr = QGenericReturnArgument(rt.name(), const_cast<void*>(ret.constData()));
    }

    const bool ok = m.invoke(m_root, Qt::DirectConnection, gr,
                             ga[0], ga[1], ga[2], ga[3],
                             ga[4], ga[5], ga[6], ga[7]);
    if (!ok) {
        m_error = QStringLiteral("invoke failed: %1").arg(method);
        return {};
    }
    m_error.clear();
    return ret;
}

bool JsSession::on(const QString& signalName, const QJSValue& callback)
{
    if (!m_root) {
        m_error = QStringLiteral("no document loaded");
        return false;
    }
    if (!callback.isCallable()) {
        m_error = QStringLiteral("on(): callback is not a function");
        return false;
    }
    QJSEngine* host = qjsEngine(this);
    if (!host) {
        m_error = QStringLiteral("on(): no host engine");
        return false;
    }

    const QByteArray want = signalName.toUtf8();
    const QMetaObject* mo = m_root->metaObject();
    for (int i = mo->methodCount() - 1; i >= 0; --i) {
        const QMetaMethod c = mo->method(i);
        if (c.methodType() != QMetaMethod::Signal || c.name() != want)
            continue;
        m_relays << new SignalRelay(m_root, c, callback, host, this);
        m_error.clear();
        return true;
    }
    m_error = QStringLiteral("no such signal: %1").arg(signalName);
    return false;
}

// -----------------------------------------------------------------------------

void JsSession::destroy()
{
    if (m_destroying || !m_engine)
        return;
    m_destroying = true;

    // Relays die immediately: no further callbacks once teardown has begun.
    qDeleteAll(m_relays);
    m_relays.clear();

    // Deferred to the top of the event loop: destroy() is normally reached from
    // inside a signal emitted BY the object graph we are about to delete.
    QTimer::singleShot(0, this, [this] {
        teardownNow();
        emit ended();
    });
}
