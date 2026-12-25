#include "session.h"

#include "event-tracker.h"
#include "repl.h"
#include "require.h"
#include "worker.h"

#include <QCoreApplication>
#include <QDir>
#include <QIODevice>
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

// The two dynamic-property names the log dispatch plane reads for per-session
// attribution (plans/009-tui-remote.md §6.4, LogCore::setTrackOrigins). Plain
// properties on purpose: the Log plugin is dlopen'd and host-portable, so this
// layer must reach it without a link or a shared symbol.
constexpr char kEngineOriginProp[] = "logOrigin";       // on the session's engine
constexpr char kScopeOriginProp[]  = "logOriginScope";  // on qApp, for a direct call

// Names the session for the duration of a DIRECT host→session call. An async
// record is attributed by the qApp event filter on the receiving object's
// engine, but a record emitted inside load()/evaluate()/invoke() has no event to
// be scoped by — it runs in the host's own frame. Restores the previous value
// rather than clearing: these calls nest (a relay callback re-entering another
// session), and the outer scope must survive the inner one.
class OriginScope {
public:
    explicit OriginScope(const QString& origin)
    {
        if (origin.isEmpty())
            return;
        m_app = QCoreApplication::instance();
        if (!m_app)
            return;
        m_prev = m_app->property(kScopeOriginProp);
        m_app->setProperty(kScopeOriginProp, origin);
    }
    ~OriginScope()
    {
        if (m_app)
            m_app->setProperty(kScopeOriginProp, m_prev);
    }
    OriginScope(const OriginScope&) = delete;
    OriginScope& operator=(const OriginScope&) = delete;

private:
    QObject* m_app = nullptr;
    QVariant m_prev;
};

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
    JsWorker::stopAll(m_engine);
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

void JsSession::setOrigin(const QString& o)
{
    m_origin = o;
    if (m_engine)
        m_engine->setProperty(kEngineOriginProp, o);
}

bool JsSession::compile(const QString& urlOrPath)
{
    if (!m_engine)
        return false;
    OriginScope scope(m_origin);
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
    OriginScope scope(m_origin);
    if (m_root) {
        m_error = QStringLiteral("session already loaded a document");
        return false;
    }

    const QUrl url = resolveDocumentUrl(urlOrPath);

    // Root module resolution at the document's directory, as for a top-level
    // script (installRuntimeOn ran before we knew the path).
    if (m_runtime.require && url.isLocalFile())
        m_runtime.require->setRootDir(QFileInfo(url.toLocalFile()).absolutePath());

    // A QIODevice handed in as an initial property (a served Screen's ttyDevice)
    // belongs to the HOST, so an event delivering bytes to it is not scoped to
    // this session — and the document's reaction to those bytes (a key handler
    // logging what the user pressed) would be attributed to the host and dropped
    // by a per-session filter. Bracket the device's readyRead instead: this
    // connection runs FIRST (made before the document exists, and Qt calls slots
    // in connection order), the document's own reader in the middle, and the
    // restoring one below LAST.
    QList<QIODevice*> scopedDevices;
    if (!m_origin.isEmpty()) {
        for (const QVariant& v : props) {
            if (auto* dev = qobject_cast<QIODevice*>(v.value<QObject*>()))
                scopedDevices << dev;
        }
    }
    for (QIODevice* dev : std::as_const(scopedDevices)) {
        connect(dev, &QIODevice::readyRead, this, [this] {
            if (auto* app = QCoreApplication::instance()) {
                m_prevScope = app->property(kScopeOriginProp);
                app->setProperty(kScopeOriginProp, m_origin);
            }
        });
    }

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
    // The closing half of the readyRead bracket — connected AFTER the document,
    // so it restores the ambient scope once every reader has run.
    for (QIODevice* dev : std::as_const(scopedDevices)) {
        connect(dev, &QIODevice::readyRead, this, [this] {
            if (auto* app = QCoreApplication::instance())
                app->setProperty(kScopeOriginProp, m_prevScope);
        });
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
    OriginScope scope(m_origin);
    return m_repl ? m_repl->evaluate(src) : QString();
}

QVariant JsSession::evaluateLogged(const QString& src)
{
    OriginScope scope(m_origin);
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
    OriginScope scope(m_origin);
    if (!m_root) {
        m_error = QStringLiteral("no document loaded");
        return {};
    }
    return m_root->property(prop.toUtf8().constData());
}

bool JsSession::set(const QString& prop, const QVariant& value)
{
    OriginScope scope(m_origin);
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
    OriginScope scope(m_origin);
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

bool JsSession::addImportPath(const QString& dir)
{
    if (!m_engine) {
        m_error = QStringLiteral("engine is gone");
        return false;
    }
    m_engine->addImportPath(QDir(dir).absolutePath());
    m_error.clear();
    return true;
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
