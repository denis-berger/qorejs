#include "js-dbus-interface.h"

#include "dbus-marshal.h"

#include "event-tracker.h"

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

thread_local EventTracker* JsDBusInterface::s_tracker = nullptr;
thread_local QQmlEngine*   JsDBusInterface::s_engine  = nullptr;

// -----------------------------------------------------------------------------

// -----------------------------------------------------------------------------
// Internal relay objects

// Forwards one D-Bus signal (received as QDBusMessage) to a JS callback.
class DbusSignalRelay : public QObject {
    Q_OBJECT

public:
    DbusSignalRelay(QJSValue cb, QQmlEngine* engine, QObject* parent)
        : QObject(parent)
        , m_cb(std::move(cb))
        , m_engine(engine)
        {}

public slots:
    void relay(const QDBusMessage& msg)
    {
        if (!m_engine || !m_cb.isCallable())
            return;

        const auto& a = msg.arguments();
        QJSValue arr = m_engine->newArray(quint32(a.size()));

        for (qsizetype i = 0; i < a.size(); ++i)
            arr.setProperty(quint32(i), DbusMarshal::convertVariant(m_engine, a[i]));

        m_cb.call({arr});
    }

private:
    QJSValue    m_cb;
    QQmlEngine* m_engine;
};

// -----------------------------------------------------------------------------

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

        if (m_tracker)
            m_tracker->release();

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

QString JsDBusInterface::lastError()   const { return m_iface ? m_iface->lastError().message() : QString(); }
QString JsDBusInterface::serviceName() const { return m_iface ? m_iface->service()    : QString(); }
QString JsDBusInterface::objectPath()  const { return m_iface ? m_iface->path()       : QString(); }
QString JsDBusInterface::ifaceName()   const { return m_iface ? m_iface->interface()  : QString(); }

// -----------------------------------------------------------------------------

QJSValue JsDBusInterface::replyToJS(const QList<QVariant>& args) const
{
    if (!s_engine)
        return QJSValue();

    QJSValue arr = s_engine->newArray(quint32(args.size()));

    for (qsizetype i = 0; i < args.size(); ++i)
        arr.setProperty(quint32(i), DbusMarshal::convertVariant(s_engine, args[i]));

    return arr;
}

// -----------------------------------------------------------------------------

QVariantList JsDBusInterface::jsToVariantList(const QJSValue& arr) const
{
    QVariantList result;

    if (arr.isUndefined() || arr.isNull())
        return result;

    if (!arr.isArray()) {
        result.append(arr.toVariant());
        return result;
    }

    const quint32 len = arr.property(QStringLiteral("length")).toUInt();
    for (quint32 i = 0; i < len; ++i)
        result.append(arr.property(i).toVariant());
    return result;
}

// -----------------------------------------------------------------------------

bool JsDBusInterface::jsToTypedList(const QJSValue& arr, const QString& signature,
                                    const QString& method, QVariantList* out) const
{
    auto fail = [&](const QString& msg) {
        if (s_engine)
            s_engine->throwError(QJSValue::TypeError,
                QStringLiteral("QDBusInterface %1(%2): %3").arg(method, signature, msg));
        return false;
    };
    QStringList types;
    QString err;
    if (!DbusMarshal::splitSignature(signature, &types, &err))
        return fail(err);
    const quint32 n = arr.isArray() ? arr.property(QStringLiteral("length")).toUInt()
                    : (arr.isUndefined() || arr.isNull()) ? 0 : 1;
    if (n != quint32(types.size()))
        return fail(QStringLiteral("%1 argument(s) for %2 type(s)").arg(n).arg(types.size()));
    out->clear();
    for (quint32 i = 0; i < n; ++i) {
        QVariant v;
        const QJSValue a = arr.isArray() ? arr.property(i) : arr;
        if (!DbusMarshal::encodeArgument(a, types[qsizetype(i)], &v, &err))
            return fail(QStringLiteral("argument %1 ('%2'): %3").arg(i).arg(types[qsizetype(i)], err));
        out->append(v);
    }
    return true;
}

QJSValue JsDBusInterface::call(const QString& method, const QJSValue& args,
                               const QString& signature)
{
    if (!m_iface)
        return QJSValue(QJSValue::UndefinedValue);

    QVariantList vargs;
    if (signature.isNull())
        vargs = jsToVariantList(args);
    else if (!jsToTypedList(args, signature, method, &vargs))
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
    if (!m_iface)
        return;

    if (!callback.isCallable()) {
        if (s_engine)
            s_engine->throwError(QJSValue::TypeError,
                QStringLiteral("QDBusInterface.callAsync: third argument must be a function"));
        return;
    }

    QVariantList vargs;
    if (signature.isNull())
        vargs = jsToVariantList(args);
    else if (!jsToTypedList(args, signature, method, &vargs))
        return;
    QDBusPendingCall pc = m_iface->asyncCallWithArgumentList(method, vargs);
    new DbusPendingCallHandler(pc, callback, s_engine, s_tracker, this);
}

// -----------------------------------------------------------------------------

bool JsDBusInterface::subscribe(const QString& signal, const QJSValue& callback)
{
    if (!m_iface || !s_engine)
        return false;

    if (!callback.isCallable()) {
        s_engine->throwError(QJSValue::TypeError,
            QStringLiteral("QDBusInterface.subscribe: second argument must be a function"));
        return false;
    }

    auto* relay = new DbusSignalRelay(callback, s_engine, this);
    return m_iface->connection().connect(
        m_iface->service(), m_iface->path(), m_iface->interface(),
        signal, relay, SLOT(relay(QDBusMessage)));
}

#include "js-dbus-interface.moc"
