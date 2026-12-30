#pragma once

#include <QDBusVirtualObject>

#include "js-bluez-object.h"

class JsBluezRequest;
class JsPairingAgent;

class JsPairingAgentObject : public QDBusVirtualObject {
    Q_OBJECT
public:
    explicit JsPairingAgentObject(JsPairingAgent* owner);
    QString introspect(const QString& path) const override;
    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& conn) override;

private:
    JsPairingAgent* m_owner;
};

// A pairing agent (org.bluez.Agent1), which Qt does not have: BlueZ asks it for every decision of the
// user. The rules are those of lib/bluez-agent.js (plans/025-bluetooth.md, pairing agent). How to
// use it: docs/qorejs/06-qore-namespace.md, "Pairing agent".
//
// A request without an answer is refused, so nothing pairs that nobody approved. The exceptions are
// a fixed `passkey` (0 or more) and `pinCode`.
//
// `defaultAgent` decides about incoming pairing, in place of a desktop session's agent, until it is
// unregistered.
class JsPairingAgent : public JsBluezObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(PairingAgent)
    Q_PROPERTY(QString capability READ capability WRITE setCapability NOTIFY capabilityChanged)
    Q_PROPERTY(bool defaultAgent READ defaultAgent WRITE setDefaultAgent NOTIFY defaultAgentChanged)
    Q_PROPERTY(int passkey READ passkey WRITE setPasskey NOTIFY passkeyChanged)
    Q_PROPERTY(QString pinCode READ pinCode WRITE setPinCode NOTIFY pinCodeChanged)

public:
    Q_INVOKABLE explicit JsPairingAgent(QObject* parent = nullptr);
    ~JsPairingAgent() override;

    QString capability() const { return m_capability; }
    void setCapability(const QString& c);
    bool defaultAgent() const { return m_defaultAgent; }
    void setDefaultAgent(bool d);
    int passkey() const { return m_passkey; }
    void setPasskey(int p);
    QString pinCode() const { return m_pinCode; }
    void setPinCode(const QString& p);

    bool handleCall(const QDBusMessage& msg, const QDBusConnection& conn);

signals:
    void capabilityChanged();
    void defaultAgentChanged();
    void passkeyChanged();
    void pinCodeChanged();
    void passkeyRequested(JsBluezRequest* request);
    void pinCodeRequested(JsBluezRequest* request);
    void confirmationRequested(JsBluezRequest* request);
    void authorizationRequested(JsBluezRequest* request);
    void serviceAuthorizationRequested(JsBluezRequest* request);
    void passkeyDisplayed(const QString& address, int passkey, int entered);
    void pinCodeDisplayed(const QString& address, const QString& pinCode);
    void canceled();

protected:
    QString validate() const override;
    bool exportObjects(QString* err) override;
    void unexportObjects() override;
    QList<QDBusMessage> registerCalls() const override;
    QDBusMessage unregisterCall() const override;

private:
    QString m_capability = QStringLiteral("KeyboardDisplay");
    bool m_defaultAgent = false;
    int m_passkey = -1;
    QString m_pinCode;
    JsPairingAgentObject* m_object = nullptr;
};
