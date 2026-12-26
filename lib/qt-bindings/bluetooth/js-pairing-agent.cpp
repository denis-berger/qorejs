#include "js-pairing-agent.h"

#include "bluez-util.h"
#include "js-bluez-request.h"

#include <QDBusObjectPath>

namespace {

const char kIface[] = "org.bluez.Agent1";

const char* const kCapabilities[] = { "DisplayOnly", "DisplayYesNo", "KeyboardOnly",
                                      "NoInputNoOutput", "KeyboardDisplay" };

int nextId = 0;

using Finish = JsBluezRequest::Finish;

bool rejected(QString* errName, QString* errText, const QString& text)
{
    *errName = QStringLiteral("org.bluez.Error.Rejected");
    *errText = text;
    return false;
}

// resolve(n): a passkey 0..999999 -> u. Only a number: true would be passkey 1.
bool passkeyReply(const QVariant& v, QVariantList* args, QString* errName, QString* errText)
{
    const bool number = v.typeId() == QMetaType::Int || v.typeId() == QMetaType::Double;
    const double d = number ? v.toDouble() : -1;
    if (!(d >= 0 && d <= 999999 && d == qint64(d)))
        return rejected(errName, errText,
                        QStringLiteral("passkey must be an integer 0..999999, got %1")
                            .arg(v.toString()));
    args->append(QVariant::fromValue(quint32(d)));
    return true;
}

// resolve("..."): a PIN code of 1..16 characters -> s.
bool pinReply(const QVariant& v, QVariantList* args, QString* errName, QString* errText)
{
    const QString pin = v.typeId() == QMetaType::QString ? v.toString() : QString();
    if (pin.isEmpty() || pin.size() > 16)
        return rejected(errName, errText,
                        QStringLiteral("PIN code must be a string of 1..16 characters"));
    args->append(pin);
    return true;
}

// Only resolve(true) accepts: neither the null of a dialog somebody closed is a yes, nor an
// answer that is missing, which arrives as resolve() (quirk #43).
bool acceptReply(const QVariant& v, QVariantList*, QString* errName, QString* errText)
{
    if (v.typeId() == QMetaType::Bool && v.toBool())
        return true;
    if (!v.isValid())
        qWarning("PairingAgent: resolve() without a value refuses, resolve(true) accepts");
    return rejected(errName, errText, QStringLiteral("refused"));
}

} // namespace

// -----------------------------------------------------------------------------

JsPairingAgentObject::JsPairingAgentObject(JsPairingAgent* owner)
    : QDBusVirtualObject(owner), m_owner(owner)
{
}

QString JsPairingAgentObject::introspect(const QString& path) const
{
    Q_UNUSED(path);
    return QStringLiteral(
        "<interface name=\"org.bluez.Agent1\">"
        "<method name=\"Release\"/>"
        "<method name=\"RequestPinCode\"><arg type=\"o\" direction=\"in\"/>"
        "<arg type=\"s\" direction=\"out\"/></method>"
        "<method name=\"DisplayPinCode\"><arg type=\"o\" direction=\"in\"/>"
        "<arg type=\"s\" direction=\"in\"/></method>"
        "<method name=\"RequestPasskey\"><arg type=\"o\" direction=\"in\"/>"
        "<arg type=\"u\" direction=\"out\"/></method>"
        "<method name=\"DisplayPasskey\"><arg type=\"o\" direction=\"in\"/>"
        "<arg type=\"u\" direction=\"in\"/><arg type=\"q\" direction=\"in\"/></method>"
        "<method name=\"RequestConfirmation\"><arg type=\"o\" direction=\"in\"/>"
        "<arg type=\"u\" direction=\"in\"/></method>"
        "<method name=\"RequestAuthorization\"><arg type=\"o\" direction=\"in\"/></method>"
        "<method name=\"AuthorizeService\"><arg type=\"o\" direction=\"in\"/>"
        "<arg type=\"s\" direction=\"in\"/></method>"
        "<method name=\"Cancel\"/>"
        "</interface>"
        "<interface name=\"org.freedesktop.DBus.Introspectable\">"
        "<method name=\"Introspect\"><arg type=\"s\" direction=\"out\"/></method>"
        "</interface>");
}

bool JsPairingAgentObject::handleMessage(const QDBusMessage& msg, const QDBusConnection& conn)
{
    if (msg.type() != QDBusMessage::MethodCallMessage)
        return false;
    const QString iface = msg.interface();
    if (msg.member() == QLatin1String("Introspect")
        && (iface.isEmpty() || iface == QLatin1String("org.freedesktop.DBus.Introspectable"))) {
        conn.send(msg.createReply({ QVariant(QStringLiteral("<node>\n") + introspect(msg.path())
                                             + QStringLiteral("\n</node>\n")) }));
        return true;
    }
    if (!iface.isEmpty() && iface != QLatin1String(kIface)) {
        conn.send(msg.createErrorReply(QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"),
                                       QStringLiteral("Unknown interface %1").arg(iface)));
        return true;
    }
    return m_owner->handleCall(msg, conn);
}

// -----------------------------------------------------------------------------

JsPairingAgent::JsPairingAgent(QObject* parent)
    : JsBluezObject(parent)
{
    setPath(QStringLiteral("/io/qorejs/pairingagent%1").arg(nextId++));
}

JsPairingAgent::~JsPairingAgent()
{
    shutdown();
}

void JsPairingAgent::setCapability(const QString& c)
{
    if (m_capability == c)
        return;
    m_capability = c;
    emit capabilityChanged();
    restart();
}

void JsPairingAgent::setDefaultAgent(bool d)
{
    if (m_defaultAgent == d)
        return;
    m_defaultAgent = d;
    emit defaultAgentChanged();
    restart();
}

void JsPairingAgent::setPasskey(int p)
{
    if (m_passkey == p)
        return;
    m_passkey = p;
    emit passkeyChanged();
}

void JsPairingAgent::setPinCode(const QString& p)
{
    if (m_pinCode == p)
        return;
    m_pinCode = p;
    emit pinCodeChanged();
}

QString JsPairingAgent::validate() const
{
    bool known = false;
    for (const char* c : kCapabilities)
        known = known || m_capability == QLatin1String(c);
    if (!known)
        return QStringLiteral("capability must be one of DisplayOnly, DisplayYesNo, "
                              "KeyboardOnly, NoInputNoOutput, KeyboardDisplay; got \"%1\"")
            .arg(m_capability);
    if (m_passkey > 999999)
        return QStringLiteral("passkey must be 0..999999 (or -1 for none), got %1").arg(m_passkey);
    if (m_pinCode.size() > 16)
        return QStringLiteral("pinCode must be 1..16 characters");
    return QString();
}

bool JsPairingAgent::exportObjects(QString* err)
{
    if (!m_object)
        m_object = new JsPairingAgentObject(this);
    if (!connection().registerVirtualObject(path(), m_object, QDBusConnection::SingleNode)) {
        *err = QStringLiteral("cannot export %1 on the %2 bus").arg(path(), bus());
        return false;
    }
    return true;
}

void JsPairingAgent::unexportObjects()
{
    connection().unregisterObject(path());
}

QList<QDBusMessage> JsPairingAgent::registerCalls() const
{
    const QString mgr = QStringLiteral("org.bluez.AgentManager1");
    QDBusMessage reg = managerCall(QStringLiteral("/org/bluez"), mgr,
                                   QStringLiteral("RegisterAgent"));
    reg << QVariant::fromValue(QDBusObjectPath(path())) << m_capability;
    if (!m_defaultAgent)
        return { reg };
    QDBusMessage def = managerCall(QStringLiteral("/org/bluez"), mgr,
                                   QStringLiteral("RequestDefaultAgent"));
    def << QVariant::fromValue(QDBusObjectPath(path()));
    return { reg, def };
}

QDBusMessage JsPairingAgent::unregisterCall() const
{
    QDBusMessage call = managerCall(QStringLiteral("/org/bluez"),
                                    QStringLiteral("org.bluez.AgentManager1"),
                                    QStringLiteral("UnregisterAgent"));
    call << QVariant::fromValue(QDBusObjectPath(path()));
    return call;
}

bool JsPairingAgent::handleCall(const QDBusMessage& msg, const QDBusConnection& conn)
{
    const QString member = msg.member();
    const QVariantList args = msg.arguments();
    const QString device = args.isEmpty() ? QString()
                                          : args.at(0).value<QDBusObjectPath>().path();
    const QString address = BluezUtil::addressOf(device);

    // A request: emit, then reject unless answered / deferred (or the fixed
    // passkey / PIN code answers).
    auto request = [&](Finish finish, auto signal, std::function<void(JsBluezRequest*)> fallback) {
        auto* r = new JsBluezRequest(msg, conn, std::move(finish));
        r->setDevice(device);
        if (member == QLatin1String("RequestConfirmation") && args.size() > 1)
            r->setPasskey(int(args.at(1).toUInt()));
        if (member == QLatin1String("AuthorizeService") && args.size() > 1)
            r->setUuid(args.at(1).toString());
        JsBluezRequest::dispatch(r, this, [this, r, signal]() { emit (this->*signal)(r); },
                                 fallback ? fallback : [member](JsBluezRequest* q) {
                                     q->reject(QStringLiteral("Rejected"),
                                               QStringLiteral("no %1 answer").arg(member));
                                 });
        return true;
    };

    if (member == QLatin1String("RequestPasskey") && args.size() == 1) {
        const int fixed = m_passkey;
        return request(passkeyReply, &JsPairingAgent::passkeyRequested,
                       fixed >= 0 ? std::function<void(JsBluezRequest*)>(
                                        [fixed](JsBluezRequest* q) { q->resolve(fixed); })
                                  : nullptr);
    }
    if (member == QLatin1String("RequestPinCode") && args.size() == 1) {
        const QString fixed = m_pinCode;
        return request(pinReply, &JsPairingAgent::pinCodeRequested,
                       !fixed.isEmpty() ? std::function<void(JsBluezRequest*)>(
                                              [fixed](JsBluezRequest* q) { q->resolve(fixed); })
                                        : nullptr);
    }
    if (member == QLatin1String("RequestConfirmation") && args.size() == 2)
        return request(acceptReply, &JsPairingAgent::confirmationRequested, nullptr);
    if (member == QLatin1String("RequestAuthorization") && args.size() == 1)
        return request(acceptReply, &JsPairingAgent::authorizationRequested, nullptr);
    if (member == QLatin1String("AuthorizeService") && args.size() == 2)
        return request(acceptReply, &JsPairingAgent::serviceAuthorizationRequested, nullptr);

    // Notices: answered at once.
    if (member == QLatin1String("DisplayPasskey") && args.size() == 3) {
        conn.send(msg.createReply());
        emit passkeyDisplayed(address, int(args.at(1).toUInt()), int(args.at(2).toUInt()));
        return true;
    }
    if (member == QLatin1String("DisplayPinCode") && args.size() == 2) {
        conn.send(msg.createReply());
        emit pinCodeDisplayed(address, args.at(1).toString());
        return true;
    }
    if (member == QLatin1String("Cancel") && args.isEmpty()) {
        conn.send(msg.createReply());
        emit canceled();
        return true;
    }
    if (member == QLatin1String("Release") && args.isEmpty()) {
        conn.send(msg.createReply());
        bluezReleased();
        return true;
    }
    conn.send(msg.createErrorReply(QStringLiteral("org.freedesktop.DBus.Error.UnknownMethod"),
                                   QStringLiteral("Unknown method %1 or wrong arguments")
                                       .arg(member)));
    return true;
}
