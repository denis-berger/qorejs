#include "js-dbus-interface.h"

#include "dbus-bus.h"
#include "dbus-marshal.h"
#include "dbus-signal-relay.h"

#include "event-tracker.h"
#include "js-args.h"
#include "js-call.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QQmlEngine>

#include <limits>
#include <utility>

thread_local EventTracker* JsDBusInterface::s_tracker = nullptr;

// -----------------------------------------------------------------------------

static QJSValue toArray(QQmlEngine& engine, const QVariantList& args)
{
    QJSValue arr = engine.newArray(quint32(args.size()));
    for (qsizetype i = 0; i < args.size(); ++i)
        arr.setProperty(quint32(i), DbusMarshal::convertVariant(&engine, args[i]));
    return arr;
}

// An error reply may come without a text, and an empty one means success.
static QString textOf(const QDBusError& error)
{
    return error.message().isEmpty() ? error.name() : error.message();
}

// -----------------------------------------------------------------------------

// Handles one async pending D-Bus call, fires JS callback on completion.
class DbusPendingCallHandler : public QObject
{
    Q_OBJECT

public:
    DbusPendingCallHandler(const QDBusPendingCall& call,
                           const QJSValue& cb,
                           QQmlEngine& engine,
                           EventTracker* tracker,
                           QObject* parent)
        : QObject(parent)
        , m_cb(cb)
        , m_engine(engine)
        , m_tracker(tracker)
    {
        if (m_tracker)
            m_tracker->retain();

        auto* w = new QDBusPendingCallWatcher(call, this);
        connect(w, &QDBusPendingCallWatcher::finished,
                this, &DbusPendingCallHandler::onFinished);
    }

    ~DbusPendingCallHandler() override
    {
        if (m_tracker)          // never answered: the interface went away
            m_tracker->release();
    }

signals:
    void done();

private slots:
    void onFinished(QDBusPendingCallWatcher* w)
    {
        const QDBusError error = w->error();
        const JsOutcome r = JsCaller(m_engine)(m_cb, {
            toArray(m_engine, w->isError() ? QVariantList() : w->reply().arguments()),
            QJSValue(textOf(error)), QJSValue(error.name()) });
        if (r.threw)
            qWarning("Uncaught exception in the callback of a D-Bus call: %s",
                     qPrintable(r.describe()));

        if (EventTracker* tracker = std::exchange(m_tracker, nullptr))
            tracker->release();
        deleteLater();
        emit done();
    }

private:
    QJSValue      m_cb;
    QQmlEngine&   m_engine;
    EventTracker* m_tracker;
};

// -----------------------------------------------------------------------------
// JsDBusInterface

JsDBusInterface::JsDBusInterface(const QString& service, const QString& path,
                                 const QString& interface, const QString& bus)
{
    if (!service.isEmpty() && !DbusMarshal::isValidBusName(service))
        m_invalid = QStringLiteral("'%1' is not a valid D-Bus service name").arg(service);
    else if (!path.isEmpty() && !DbusMarshal::isValidObjectPath(path))
        m_invalid = QStringLiteral("'%1' is not a valid D-Bus object path").arg(path);
    else if (!interface.isEmpty() && !DbusMarshal::isValidInterfaceName(interface))
        m_invalid = QStringLiteral("'%1' is not a valid D-Bus interface name").arg(interface);
    if (!m_invalid.isEmpty())
        return;
    const QDBusConnection conn = busNamed(bus, &m_invalid);
    if (!m_invalid.isEmpty())
        return;

    // Parent m_iface to this so it is destroyed with us.
    m_iface = new QDBusInterface(service, path, interface, conn, this);
}

// -----------------------------------------------------------------------------

JsDBusInterface::~JsDBusInterface()
{
    // They end through our members, which ~QObject would find gone.
    qDeleteAll(findChildren<DbusSignalRelay*>(Qt::FindDirectChildrenOnly));
}

// -----------------------------------------------------------------------------

void JsDBusInterface::hold()
{
    if (m_holds++ == 0)
        m_pin.pin(this);
}

void JsDBusInterface::letGo()
{
    if (--m_holds == 0)
        m_pin.unpin(this);
}

// -----------------------------------------------------------------------------

bool JsDBusInterface::isValid() const
{
    // QDBusInterface::isValid() requires successful introspection which can
    // fail before the event loop starts. Check the connection and service
    // name instead — this is what matters for calling methods.
    return m_iface
        && m_iface->connection().isConnected()
        && !m_iface->service().isEmpty()
        && !m_iface->path().isEmpty();
}

// -----------------------------------------------------------------------------

void JsDBusInterface::setTimeout(double ms)
{
    // Not 0: libdbus would give up before it has read an answer.
    if (ms != -1 && !(ms >= 1 && ms <= std::numeric_limits<int>::max())) {
        throwFor(this, QJSValue::RangeError,
                 QStringLiteral("QDBusInterface.setTimeout: out of range: %1 ms").arg(ms));
        return;
    }
    if (m_iface)
        m_iface->setTimeout(int(ms));
}

int JsDBusInterface::timeout() const { return m_iface ? m_iface->timeout() : -1; }

void JsDBusInterface::setInteractiveAuthorizationAllowed(bool enable)
{
    if (m_iface)
        m_iface->setInteractiveAuthorizationAllowed(enable);
}

bool JsDBusInterface::isInteractiveAuthorizationAllowed() const
{
    return m_iface && m_iface->isInteractiveAuthorizationAllowed();
}

// -----------------------------------------------------------------------------

QDBusError JsDBusInterface::error() const { return m_error ? *m_error : m_iface->lastError(); }

QString JsDBusInterface::lastError()   const { return m_iface ? textOf(error()) : m_invalid; }
QString JsDBusInterface::lastErrorName() const
{
    return m_iface ? error().name() : QDBusError::errorString(QDBusError::InvalidArgs);
}
QString JsDBusInterface::serviceName() const { return m_iface ? m_iface->service()    : QString(); }
QString JsDBusInterface::objectPath()  const { return m_iface ? m_iface->path()       : QString(); }
QString JsDBusInterface::ifaceName()   const { return m_iface ? m_iface->interface()  : QString(); }

// -----------------------------------------------------------------------------

bool JsDBusInterface::toArguments(const QJSValue& args, const QString& signature,
                                  const QString& method, QVariantList* out) const
{
    auto fail = [&](const QString& msg) {
        if (QQmlEngine* engine = engineOf(this))
            engine->throwError(QJSValue::TypeError,
                QStringLiteral("QDBusInterface %1(%2): %3").arg(method, signature, msg));
        return false;
    };
    // Qt cuts a method name at the first dot; the rest is not sent.
    if (!DbusMarshal::isValidMemberName(method.section(u'.', 0, 0)))
        return fail(QStringLiteral("not a valid D-Bus method name"));

    const bool typed = !signature.isNull();
    QStringList types;
    QString err;
    if (typed && !DbusMarshal::splitSignature(signature, &types, &err))
        return fail(err);
    const quint32 n = args.isArray() ? args.property(QStringLiteral("length")).toUInt()
                    : (args.isUndefined() || args.isNull()) ? 0 : 1;
    if (typed && n != quint32(types.size()))
        return fail(QStringLiteral("%1 argument(s) for %2 type(s)").arg(n).arg(types.size()));

    for (quint32 i = 0; i < n; ++i) {
        QVariant v;
        const QJSValue a = args.isArray() ? args.property(i) : args;
        if (typed) {
            const QString& type = types[qsizetype(i)];
            if (!DbusMarshal::encodeArgument(a, type, &v, &err))
                return fail(QStringLiteral("argument %1 ('%2'): %3").arg(i).arg(type, err));
        } else if (!DbusMarshal::naturalArgument(a, &v, &err)) {
            return fail(QStringLiteral("argument %1: %2").arg(i).arg(err));
        }
        out->append(v);
    }
    return true;
}

// -----------------------------------------------------------------------------

QDBusMessage JsDBusInterface::send(const QString& method, const QVariantList& args)
{
    m_error.reset();
    if (!m_iface->isInteractiveAuthorizationAllowed())
        return m_iface->callWithArgumentList(QDBus::AutoDetect, method, args);

    // callWithArgumentList() does not pass the flag on (Qt 6.8 to 6.12), the asynchronous
    // call does.
    QDBusMessage msg = QDBusMessage::createMethodCall(m_iface->service(), m_iface->path(),
                                                      m_iface->interface(),
                                                      method.section(u'.', 0, 0));
    msg.setArguments(args);
    msg.setInteractiveAuthorizationAllowed(true);
    const QDBusMessage reply = m_iface->connection().call(msg, QDBus::Block, m_iface->timeout());
    m_error = QDBusError(reply);
    return reply;
}

// -----------------------------------------------------------------------------

QJSValue JsDBusInterface::call(const QString& method, const QJSValue& args,
                               const QString& signature)
{
    QQmlEngine* engine = engineOf(this);
    if (!m_iface || !engine)
        return QJSValue(QJSValue::UndefinedValue);

    QVariantList vargs;
    if (!toArguments(args, signature, method, &vargs))
        return QJSValue(QJSValue::UndefinedValue);
    const QDBusMessage reply = send(method, vargs);
    if (reply.type() == QDBusMessage::ErrorMessage)
        return QJSValue(QJSValue::UndefinedValue);

    // Qt gives a reply without values an invalid one.
    QVariantList values = reply.arguments();
    if (values.size() == 1 && !values.constFirst().isValid())
        values.clear();
    return toArray(*engine, values);
}

// -----------------------------------------------------------------------------

void JsDBusInterface::callAsync(const QString& method,
                                const QJSValue& args,
                                const QJSValue& callback,
                                const QString& signature)
{
    QQmlEngine* engine = engineOf(this);
    if (!engine)
        return;
    if (!callback.isCallable()) {
        engine->throwError(QJSValue::TypeError,
            QStringLiteral("QDBusInterface.callAsync: third argument must be a function"));
        return;
    }

    QVariantList vargs;
    if (!toArguments(args, signature, method, &vargs))
        return;
    // Cut as in call(): here Qt does not, and libdbus aborts the process over the dot.
    const QDBusPendingCall pc = m_iface
        ? m_iface->asyncCallWithArgumentList(method.section(u'.', 0, 0), vargs)
        : QDBusPendingCall::fromError(QDBusError(QDBusError::InvalidArgs, m_invalid));
    auto* handler = new DbusPendingCallHandler(pc, callback, *engine, s_tracker, this);
    hold();
    connect(handler, &DbusPendingCallHandler::done, this, &JsDBusInterface::letGo);
}

// -----------------------------------------------------------------------------

bool JsDBusInterface::subscribe(const QString& signal, const QJSValue& callback)
{
    QQmlEngine* engine = engineOf(this);
    if (!m_iface || !engine)
        return false;

    if (!callback.isCallable()) {
        engine->throwError(QJSValue::TypeError,
            QStringLiteral("QDBusInterface.subscribe: second argument must be a function"));
        return false;
    }

    auto* relay = new DbusSignalRelay(callback, *engine, m_iface->connection(), this);
    if (!relay->subscribe(m_iface->service(), m_iface->path(), m_iface->interface(), signal,
                          [this] { letGo(); })) {
        delete relay;
        return false;
    }
    hold();
    return true;
}

// -----------------------------------------------------------------------------

bool JsDBusInterface::unsubscribe(const QString& signal)
{
    bool any = false;
    const auto relays = findChildren<DbusSignalRelay*>(Qt::FindDirectChildrenOnly);
    for (DbusSignalRelay* relay : relays) {
        if (relay->member() != signal || !relay->stop())
            continue;
        relay->deleteLater();       // it may be the caller
        any = true;
    }
    return any;
}

#include "js-dbus-interface.moc"
