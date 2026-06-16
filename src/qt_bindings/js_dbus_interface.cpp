#include "js_dbus_interface.h"

#include "event_tracker.h"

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

static QJSValue convertVariant(QJSEngine* engine, const QVariant& v);

static QJSValue convertList(QJSEngine* engine, const QVariantList& list)
{
    QJSValue arr = engine->newArray(quint32(list.size()));
    for (qsizetype i = 0; i < list.size(); ++i)
        arr.setProperty(quint32(i), convertVariant(engine, list[i]));
    return arr;
}

// -----------------------------------------------------------------------------
// Read one element from arg using its D-Bus type signature so the right
// typed extraction operator is called. operator>>(QVariant&) only works
// for the 'v' (variant) type; calling it on plain types (e.g. 'i') crashes.
static QJSValue readElement(QJSEngine* engine, const QDBusArgument& arg);

// -----------------------------------------------------------------------------

static QJSValue convertDbusArgument(QJSEngine* engine, const QDBusArgument& arg)
{
    switch (arg.currentType()) {
    case QDBusArgument::ArrayType: {
        QJSValue arr = engine->newArray(0);
        quint32 idx = 0;

        arg.beginArray();
        while (!arg.atEnd())
            arr.setProperty(idx++, readElement(engine, arg));
        arg.endArray();

        arr.setProperty(QStringLiteral("length"), idx);
        return arr;
    }

    case QDBusArgument::MapType: {
        QJSValue obj = engine->newObject();

        arg.beginMap();
        while (!arg.atEnd()) {
            arg.beginMapEntry();
            QJSValue key = readElement(engine, arg);
            QJSValue val = readElement(engine, arg);
            arg.endMapEntry();
            obj.setProperty(key.toString(), val);
        }
        arg.endMap();

        return obj;
    }

    case QDBusArgument::StructureType: {
        QJSValue arr = engine->newArray(0);
        quint32 idx = 0;

        arg.beginStructure();
        while (!arg.atEnd())
            arr.setProperty(idx++, readElement(engine, arg));
        arg.endStructure();

        arr.setProperty(QStringLiteral("length"), idx);
        return arr;
    }

    default:
        return readElement(engine, arg);
    }
}

// -----------------------------------------------------------------------------

static QJSValue readElement(QJSEngine* engine, const QDBusArgument& arg)
{
    // Dispatch on the D-Bus type signature of the current element so we call
    // the right typed operator>> instead of the variant-only QVariant overload.
    const QString sig = arg.currentSignature();
    if (sig.isEmpty())
        return QJSValue();

    const QChar t = sig[0];
    if (t == QLatin1Char('b')) { bool v;            arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('y')) { uchar v;           arg >> v; return engine->toScriptValue(uint(v)); }
    if (t == QLatin1Char('n')) { short v;           arg >> v; return engine->toScriptValue(int(v)); }
    if (t == QLatin1Char('q')) { ushort v;          arg >> v; return engine->toScriptValue(uint(v)); }
    if (t == QLatin1Char('i')) { int v;             arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('u')) { uint v;            arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('x')) { qlonglong v;       arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('t')) { qulonglong v;      arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('d')) { double v;          arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('s')) { QString v;         arg >> v; return engine->toScriptValue(v); }
    if (t == QLatin1Char('o')) { QDBusObjectPath v; arg >> v; return engine->toScriptValue(v.path()); }
    if (t == QLatin1Char('g')) { QDBusSignature v;  arg >> v; return engine->toScriptValue(v.signature()); }
    if (t == QLatin1Char('v')) { QDBusVariant v;    arg >> v; return convertVariant(engine, v.variant()); }

    // Complex type: recurse through convertDbusArgument.
    return convertDbusArgument(engine, arg);
}

// -----------------------------------------------------------------------------

static QJSValue convertVariant(QJSEngine* engine, const QVariant& v)
{
    // Complex D-Bus types (arrays, dicts, structs) arrive as QDBusArgument.
    if (v.metaType() == QMetaType::fromType<QDBusArgument>())
        return convertDbusArgument(engine, v.value<QDBusArgument>());

    switch (v.typeId()) {
    case QMetaType::Bool:         return engine->toScriptValue(v.toBool());
    case QMetaType::Int:          return engine->toScriptValue(v.toInt());
    case QMetaType::UInt:         return engine->toScriptValue(v.toUInt());
    case QMetaType::LongLong:     return engine->toScriptValue(v.toLongLong());
    case QMetaType::ULongLong:    return engine->toScriptValue(v.toULongLong());
    case QMetaType::Double:       return engine->toScriptValue(v.toDouble());
    case QMetaType::QString:      return engine->toScriptValue(v.toString());
    case QMetaType::QByteArray:   return engine->toScriptValue(v.toByteArray());

    case QMetaType::QStringList: {
        const auto sl = v.toStringList();
        QJSValue arr = engine->newArray(quint32(sl.size()));

        for (qsizetype i = 0; i < sl.size(); ++i)
            arr.setProperty(quint32(i), engine->toScriptValue(sl[i]));

        return arr;
    }

    case QMetaType::QVariantList:
        return convertList(engine, v.toList());

    case QMetaType::QVariantMap: {
        const auto map = v.toMap();
        QJSValue obj = engine->newObject();

        for (auto it = map.cbegin(); it != map.cend(); ++it)
            obj.setProperty(it.key(), convertVariant(engine, it.value()));

        return obj;
    }

    default:
        break;
    }

    // D-Bus-specific value types
    if (v.canConvert<QDBusObjectPath>())
        return engine->toScriptValue(v.value<QDBusObjectPath>().path());

    if (v.canConvert<QDBusSignature>())
        return engine->toScriptValue(v.value<QDBusSignature>().signature());

    if (v.canConvert<QDBusVariant>())
        return convertVariant(engine, v.value<QDBusVariant>().variant());

    return engine->toScriptValue(v.toString());
}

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
            arr.setProperty(quint32(i), convertVariant(m_engine, a[i]));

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
                    arr.setProperty(quint32(i), convertVariant(m_engine, a[i]));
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
        arr.setProperty(quint32(i), convertVariant(s_engine, args[i]));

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

QJSValue JsDBusInterface::call(const QString& method, const QJSValue& args)
{
    if (!m_iface)
        return QJSValue(QJSValue::UndefinedValue);

    QVariantList vargs = jsToVariantList(args);
    QDBusMessage reply = m_iface->callWithArgumentList(QDBus::AutoDetect, method, vargs);

    if (reply.type() == QDBusMessage::ErrorMessage)
        return QJSValue(QJSValue::UndefinedValue);

    return replyToJS(reply.arguments());
}

// -----------------------------------------------------------------------------

void JsDBusInterface::callAsync(const QString& method,
                                const QJSValue& args,
                                const QJSValue& callback)
{
    if (!m_iface)
        return;

    if (!callback.isCallable()) {
        if (s_engine)
            s_engine->throwError(QJSValue::TypeError,
                QStringLiteral("QDBusInterface.callAsync: third argument must be a function"));
        return;
    }

    QVariantList vargs = jsToVariantList(args);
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

#include "js_dbus_interface.moc"
