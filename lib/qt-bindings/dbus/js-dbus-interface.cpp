#include "js-dbus-interface.h"

#include "dbus-marshal.h"
#include "dbus-signal-relay.h"

#include "event-tracker.h"
#include "js-args.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusSignature>
#include <QDBusVariant>
#include <QJSEngine>
#include <QQmlEngine>

#include <utility>

thread_local EventTracker* JsDBusInterface::s_tracker = nullptr;

// -----------------------------------------------------------------------------

// -----------------------------------------------------------------------------
// Internal relay objects

// Handles one async pending D-Bus call, fires JS callback on completion.
class DbusPendingCallHandler : public QObject
{
    Q_OBJECT

public:
    DbusPendingCallHandler(const QDBusPendingCall& call,
                           QJSValue cb,
                           QQmlEngine* engine,
                           EventTracker* tracker,
                           QObject* parent)
        : QObject(parent)
        , m_cb(std::move(cb))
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

private slots:
    void onFinished(QDBusPendingCallWatcher* w)
    {
        if (m_engine && m_cb.isCallable()) {
            QJSValue arr = m_engine->newArray(0);
            QString errStr;

            if (w->isError()) {
                errStr = w->error().message();
            } else {
                const auto& a = w->reply().arguments();
                arr = m_engine->newArray(quint32(a.size()));
                for (qsizetype i = 0; i < a.size(); ++i)
                    arr.setProperty(quint32(i), DbusMarshal::convertVariant(m_engine, a[i]));
            }

            m_cb.call({arr, m_engine->toScriptValue(errStr)});
        }

        if (EventTracker* tracker = std::exchange(m_tracker, nullptr))
            tracker->release();

        deleteLater();
    }

private:
    QJSValue    m_cb;
    QQmlEngine* m_engine;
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

    QDBusConnection conn = (bus == QLatin1String("system"))
                           ? QDBusConnection::systemBus()
                           : QDBusConnection::sessionBus();
    // Parent m_iface to this so it is destroyed with us.
    m_iface = new QDBusInterface(service, path, interface, conn, this);
}

// -----------------------------------------------------------------------------

JsDBusInterface::~JsDBusInterface() = default;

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

QString JsDBusInterface::lastError()   const { return m_iface ? m_iface->lastError().message() : m_invalid; }
QString JsDBusInterface::serviceName() const { return m_iface ? m_iface->service()    : QString(); }
QString JsDBusInterface::objectPath()  const { return m_iface ? m_iface->path()       : QString(); }
QString JsDBusInterface::ifaceName()   const { return m_iface ? m_iface->interface()  : QString(); }

// -----------------------------------------------------------------------------

QJSValue JsDBusInterface::replyToJS(const QList<QVariant>& args) const
{
    QQmlEngine* engine = engineOf(this);
    if (!engine)
        return QJSValue();

    QJSValue arr = engine->newArray(quint32(args.size()));

    for (qsizetype i = 0; i < args.size(); ++i)
        arr.setProperty(quint32(i), DbusMarshal::convertVariant(engine, args[i]));

    return arr;
}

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

QJSValue JsDBusInterface::call(const QString& method, const QJSValue& args,
                               const QString& signature)
{
    if (!m_iface)
        return QJSValue(QJSValue::UndefinedValue);

    QVariantList vargs;
    if (!toArguments(args, signature, method, &vargs))
        return QJSValue(QJSValue::UndefinedValue);
    QDBusMessage reply = m_iface->callWithArgumentList(QDBus::AutoDetect, method, vargs);

    if (reply.type() == QDBusMessage::ErrorMessage)
        return QJSValue(QJSValue::UndefinedValue);

    return replyToJS(reply.arguments());
}

// -----------------------------------------------------------------------------

void JsDBusInterface::callAsync(const QString& method,
                                const QJSValue& args,
                                const QJSValue& callback,
                                const QString& signature)
{
    QQmlEngine* engine = engineOf(this);
    if (!callback.isCallable()) {
        if (engine)
            engine->throwError(QJSValue::TypeError,
                QStringLiteral("QDBusInterface.callAsync: third argument must be a function"));
        return;
    }

    QVariantList vargs;
    if (!toArguments(args, signature, method, &vargs))
        return;
    const QDBusPendingCall pc = m_iface
        ? m_iface->asyncCallWithArgumentList(method, vargs)
        : QDBusPendingCall::fromError(QDBusError(QDBusError::InvalidArgs, m_invalid));
    new DbusPendingCallHandler(pc, callback, engine, s_tracker, this);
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

    auto* relay = new DbusSignalRelay(callback, engine, this);
    return relay->subscribe(m_iface->connection(), m_iface->service(), m_iface->path(),
                            m_iface->interface(), signal);
}

#include "js-dbus-interface.moc"
