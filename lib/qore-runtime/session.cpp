#include "session.h"

#include "event-tracker.h"
#include "js-bytes.h"
#include "js-call.h"
#include "repl.h"
#include "require.h"
#include "worker.h"

#include <QCoreApplication>
#include <QDir>
#include <QIODevice>
#include <QFileInfo>
#include <QJSEngine>
#include <QMetaMethod>
#include <QMetaProperty>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlIncubator>
#include <QSequentialIterable>
#include <QTimer>
#include <QUrl>

#include <functional>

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

// The errorString for a value that has no copy (plainCopy()).
constexpr char kStaysInside[] = "a function or an object of the session cannot leave it";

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

// Copies `v` so that nothing in it belongs to an engine: a JS object or array
// becomes a map or a list, at every depth. What has no copy is left out, and
// `lost` set: a function, and a QObject that `admit` turns down.
QVariant plainCopy(const QVariant& v, const std::function<bool(QObject*)>& admit,
                   bool* lost)
{
    const QMetaType type = v.metaType();
    if (type == QMetaType::fromType<QJSValue>()) {
        const QVariant copy = v.value<QJSValue>().toVariant();
        if (copy.metaType() != type)
            return plainCopy(copy, admit, lost);
        *lost = true;                       // a function has no other form
        return {};
    }
    if (type.flags() & QMetaType::PointerToQObject) {
        QObject* o = v.value<QObject*>();
        if (!o || admit(o))
            return v;
        *lost = true;
        return {};
    }
    if (type.flags() & QMetaType::IsQmlList) {
        *lost = true;
        return {};
    }
    if (type == QMetaType::fromType<QVariantList>()) {
        QVariantList list = v.toList();
        for (QVariant& item : list)
            item = plainCopy(item, admit, lost);
        return list;
    }
    if (type == QMetaType::fromType<QVariantMap>()) {
        QVariantMap map = v.toMap();
        for (QVariant& item : map)
            item = plainCopy(item, admit, lost);
        return map;
    }
    return v;
}

// The same as a value of `engine`. By hand for a list: QJSEngine makes it a
// sequence wrapper, which Array.isArray() does not accept.
QJSValue toEngine(QJSEngine* engine, const QVariant& v)
{
    if (v.metaType() == QMetaType::fromType<QVariantList>()) {
        const QVariantList list = v.toList();
        QJSValue array = engine->newArray(uint(list.size()));
        for (qsizetype i = 0; i < list.size(); ++i)
            array.setProperty(quint32(i), toEngine(engine, list.at(i)));
        return array;
    }
    if (v.metaType() == QMetaType::fromType<QVariantMap>()) {
        const QVariantMap map = v.toMap();
        QJSValue object = engine->newObject();
        for (auto it = map.cbegin(); it != map.cend(); ++it)
            object.setProperty(it.key(), toEngine(engine, it.value()));
        return object;
    }
    if (v.metaType() == QMetaType::fromType<QByteArray>())
        return engine->toScriptValue(toScript(v.toByteArray()));
    return engine->toScriptValue(v);
}

// The same in a QVariant. Only a list or a map needs the help.
QVariant boxed(QJSEngine* engine, const QVariant& v)
{
    const QMetaType type = v.metaType();
    if (engine && (type == QMetaType::fromType<QVariantList>() ||
                   type == QMetaType::fromType<QVariantMap>()))
        return QVariant::fromValue(toEngine(engine, v));
    return v;
}

// A value for a property or parameter of `type`. QVariant converts a list to
// no typed one (`list<int>`), and QML then takes it for an empty list.
QVariant forType(QJSEngine* engine, const QVariant& v, QMetaType type)
{
    if (type == QMetaType::fromType<QVariant>())
        return boxed(engine, v);
    const QMetaType iterable = QMetaType::fromType<QSequentialIterable>();
    if (v.metaType() == QMetaType::fromType<QVariantList>() && v.metaType() != type &&
        QMetaType::canView(type, iterable)) {
        QVariant typed(type);
        QSequentialIterable out = typed.view<QSequentialIterable>();
        for (const QVariant& item : v.toList())
            out.addValue(item);
        return typed;
    }
    return v;
}

// Generic signal -> JS callback relay. A moc-less QObject whose only "slot" is
// the one virtual id past QObject's own methods: QMetaObject::connect() binds a
// signal of ANY signature to it, and qt_metacall unpacks the raw argument array
// against the signal's parameter metatypes. This is QQmlBoundSignal in
// miniature; it exists because the host must connect to a signal whose name is
// only known at runtime. Deliberately NOT Q_OBJECT — moc would generate its own
// qt_metacall over this override.
class SignalRelay : public QObject {
public:
    using Convert = std::function<QVariant(const QVariant&)>;
    SignalRelay(QObject* sender, const QMetaMethod& sig, const QJSValue& cb,
                QJSEngine* hostEngine, Convert outbound, QObject* parent)
        : QObject(parent), m_sig(sig), m_cb(cb), m_engine(hostEngine)
        , m_outbound(std::move(outbound))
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
            const QMetaType type = m_sig.parameterMetaType(i);
            const QVariant v = type == QMetaType::fromType<QVariant>()
                ? *static_cast<const QVariant*>(a[i + 1]) : QVariant(type, a[i + 1]);
            args << toEngine(m_engine, m_outbound(v));
        }
        // Signal handlers see ALL arguments (quirk #3).
        const JsOutcome r = m_call(m_cb, args);
        if (r.threw) {
            qWarning("Session: uncaught %s in '%s' handler",
                     qPrintable(r.summary()), m_sig.name().constData());
        }
    }

    QMetaMethod m_sig;
    QJSValue    m_cb;
    QJSEngine*  m_engine;
    Convert     m_outbound;
    JsCaller    m_call { *m_engine };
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
    opts.maxSessions         = s_max;  // installRuntimeOn sets it for the thread
    m_runtime = installRuntimeOn(*m_engine, *s_tracker, opts);

    m_repl = new Repl(*m_engine, m_engine);

    const auto quit = [this](int code) {
        if (isSignalConnected(QMetaMethod::fromSignal(&JsSession::quitRequested)))
            emit quitRequested(code);
        else
            qWarning("Session: Qt.quit() ends nothing here");
    };
    connect(m_engine, &QQmlEngine::quit, this, [quit] { quit(0); });
    connect(m_engine, &QQmlEngine::exit, this, quit);

    // A live session is a long-lived actor (quirk #31): a purely declarative
    // document holds no async refcount, so without this a host with auto-quit
    // enabled would idle-quit out from under it.
    s_tracker->retain();
    ++s_live;
}

JsSession::~JsSession()
{
    if (!m_engine)
        return;                    // the cap was reached: there never was one

    // Reached from the event loop, also after a destroy() in the middle of an
    // on() callback: QML deletes later. The relays go first, or the document
    // could still call the host while it is taken apart.
    qDeleteAll(m_relays);
    JsWorker::stopAll(m_engine);
    closeDocument();
    delete m_engine;
    s_tracker->release();
    --s_live;
}

void JsSession::closeDocument()
{
    for (const QMetaObject::Connection& c : std::as_const(m_scopeConnections))
        disconnect(c);
    m_scopeConnections.clear();
    delete m_root;
    delete m_component;
    m_component = nullptr;
}

// -----------------------------------------------------------------------------
// The seam.
//
// Every engine that has seen an object without a parent takes it for its own and
// deletes it with its last reference, or with itself. For an object two engines
// have seen that is the wrong moment for one of them, and when one engine goes,
// Qt forgets what the other knew. So the first session a parentless host object
// is lent to ends that: from then on it belongs to the host ENGINE and is deleted
// with it, or by its own deleteLater().

void JsSession::lend(QObject* o)
{
    m_lent.removeIf([](const QPointer<QObject>& p) { return p.isNull(); });
    if (m_lent.contains(o))
        return;
    m_lent << o;
    if (QJSEngine* host = qjsEngine(this); host && !o->parent())
        o->setParent(host);
}

QVariant JsSession::inbound(const QVariant& v, bool* lost)
{
    return plainCopy(v, [this](QObject* o) { lend(o); return true; }, lost);
}

QVariant JsSession::outbound(const QVariant& v, bool* lost)
{
    return plainCopy(v, [this](QObject* o) { return m_lent.contains(o); }, lost);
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

namespace {

// Sees the root of a document when its objects exist and nothing of it runs yet, and
// stops there.
class RootLook : public QQmlIncubator {
public:
    explicit RootLook(const QString& property)
        : QQmlIncubator(Synchronous), m_property(property.toUtf8()) {}

    // Deleted here and not when the event loop gets to it: the engine may be gone by then.
    ~RootLook() override { delete m_root; }

    bool found() const { return m_found; }

protected:
    void setInitialState(QObject* root) override
    {
        m_found = root->metaObject()->indexOfProperty(m_property.constData()) >= 0;
        m_root = root;
        clear();                   // aborts the creation
    }

private:
    const QByteArray  m_property;
    QPointer<QObject> m_root;
    bool              m_found = false;
};

} // namespace

bool JsSession::rootHas(const QString& urlOrPath, const QString& property)
{
    if (!m_engine)
        return false;
    OriginScope scope(m_origin);
    QQmlComponent component(m_engine, resolveDocumentUrl(urlOrPath));
    if (component.isError()) {
        m_error = component.errorString();
        return false;
    }
    RootLook look(property);
    component.create(look, m_engine->rootContext());
    m_error.clear();
    return look.found();
}

// -----------------------------------------------------------------------------

QString JsSession::rootDir() const
{
    return m_runtime.require ? m_runtime.require->rootDir() : QString();
}

void JsSession::setRootDir(const QString& dir)
{
    if (m_runtime.require)
        m_runtime.require->setRootDir(dir);
}

// -----------------------------------------------------------------------------

bool JsSession::load(const QString& urlOrPath, const QVariantMap& props)
{
    if (!m_engine)
        return false;
    OriginScope scope(m_origin);
    if (m_root) {
        m_error = QStringLiteral("session already loaded a document");
        return false;
    }

    QVariantMap initial;
    for (auto it = props.cbegin(); it != props.cend(); ++it) {
        bool lost = false;
        initial.insert(it.key(), inbound(it.value(), &lost));
        if (lost) {
            m_error = QStringLiteral("%1: a function cannot cross into a session").arg(it.key());
            return false;
        }
    }

    closeDocument();               // what a document that deleted itself left behind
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
        m_scopeConnections << connect(dev, &QIODevice::readyRead, this, [this] {
            if (auto* app = QCoreApplication::instance()) {
                m_prevScope = app->property(kScopeOriginProp);
                app->setProperty(kScopeOriginProp, m_origin);
            }
        });
    }

    m_component = new QQmlComponent(m_engine, url);
    if (m_component->isError()) {
        m_error = m_component->errorString();
        closeDocument();
        return false;
    }

    // createWithInitialProperties() in its steps: what a value must become
    // depends on the property, which only the made object tells.
    m_root = m_component->beginCreate(m_engine->rootContext());
    if (m_root) {
        const QMetaObject* mo = m_root->metaObject();
        for (auto it = initial.begin(); it != initial.end(); ++it) {
            const int index = mo->indexOfProperty(it.key().toUtf8().constData());
            if (index >= 0)
                *it = forType(m_engine, *it, mo->property(index).metaType());
        }
        m_component->setInitialProperties(m_root, initial);
        m_component->completeCreate();
    }
    if (!m_root || m_component->isError()) {
        m_error = m_component->errorString();
        closeDocument();
        return false;
    }
    // The closing half of the readyRead bracket — connected AFTER the document,
    // so it restores the ambient scope once every reader has run.
    for (QIODevice* dev : std::as_const(scopedDevices)) {
        m_scopeConnections << connect(dev, &QIODevice::readyRead, this, [this] {
            if (auto* app = QCoreApplication::instance())
                app->setProperty(kScopeOriginProp, m_prevScope);
        });
    }

    // Two engines, one object: the session engine's GC must not race our
    // explicit delete.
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
    const QByteArray name = prop.toUtf8();
    if (m_root->metaObject()->indexOfProperty(name.constData()) < 0) {
        m_error = QStringLiteral("no such property: %1").arg(prop);
        return {};
    }
    m_error.clear();
    bool lost = false;
    const QVariant value = outbound(m_root->property(name.constData()), &lost);
    if (lost)
        m_error = QStringLiteral("%1: %2").arg(prop, QLatin1String(kStaysInside));
    return boxed(qjsEngine(this), value);
}

bool JsSession::set(const QString& prop, const QVariant& value)
{
    OriginScope scope(m_origin);
    if (!m_root) {
        m_error = QStringLiteral("no document loaded");
        return false;
    }
    // Looked up first: setProperty() CREATES a property it does not know.
    const QMetaObject* mo = m_root->metaObject();
    const int index = mo->indexOfProperty(prop.toUtf8().constData());
    if (index < 0) {
        m_error = QStringLiteral("no such property: %1").arg(prop);
        return false;
    }
    const QMetaProperty property = mo->property(index);
    if (!property.isWritable()) {
        m_error = QStringLiteral("read-only property: %1").arg(prop);
        return false;
    }
    bool lost = false;
    QVariant plain = inbound(value, &lost);
    if (lost) {
        m_error = QStringLiteral("%1: a function cannot cross into a session").arg(prop);
        return false;
    }
    plain = forType(m_engine, plain, property.metaType());
    if (!property.write(m_root, plain)) {
        m_error = QStringLiteral("%1: the value is not convertible to %2")
                      .arg(prop, QString::fromLatin1(property.typeName()));
        return false;
    }
    m_error.clear();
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
    QVariantList held;
    for (const QVariant& arg : args) {
        bool lost = false;
        held << inbound(arg, &lost);
        if (lost) {
            m_error = QStringLiteral("argument %1: a function cannot cross into a session")
                          .arg(held.size() - 1);
            return {};
        }
    }
    QGenericArgument ga[8];
    for (int i = 0; i < held.size(); ++i) {
        const QMetaType t = m.parameterMetaType(i);
        if (t.id() == QMetaType::QVariant) {
            held[i] = boxed(m_engine, held.at(i));
            ga[i] = QGenericArgument("QVariant", &held[i]);
        } else {
            held[i] = forType(m_engine, held.at(i), t);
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
    bool lost = false;
    ret = outbound(ret, &lost);
    if (lost)
        m_error = QStringLiteral("%1(): %2").arg(method, QLatin1String(kStaysInside));
    return boxed(qjsEngine(this), ret);
}

bool JsSession::setGlobal(const QString& name, const QVariant& value)
{
    if (!m_engine)
        return false;
    bool lost = false;
    const QVariant plain = inbound(value, &lost);
    if (lost) {
        m_error = QStringLiteral("%1: a function cannot cross into a session").arg(name);
        return false;
    }
    m_engine->globalObject().setProperty(name, toEngine(m_engine, plain));
    m_error.clear();
    return true;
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
        m_relays << new SignalRelay(m_root, c, callback, host,
            [this](const QVariant& v) {
                bool lost = false;
                return outbound(v, &lost);
            }, this);
        m_error.clear();
        return true;
    }
    m_error = QStringLiteral("no such signal: %1").arg(signalName);
    return false;
}
