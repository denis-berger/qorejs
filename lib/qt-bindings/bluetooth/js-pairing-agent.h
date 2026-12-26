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

// PairingAgent — a BlueZ pairing agent (org.bluez.Agent1) registered with
// AgentManager1. Qt 6 has no pairing-agent API; BlueZ runs pairing itself
// but asks an agent for every user decision. Same policy as
// lib/bluez-agent.js (plans/025-bluetooth.md, pairing agent).
//
//   PairingAgent {
//       capability: "DisplayOnly"
//       defaultAgent: true                  // decides INCOMING pairing
//       active: true
//       onPasskeyDisplayed: (address, passkey, entered) => console.log(passkey)
//       onConfirmationRequested: (request) => request.resolve(true)
//   }
//
// `active` / `registered` / errorOccurred: JsBluezObject. capability (BlueZ
// negotiates the method from it): "DisplayOnly", "DisplayYesNo",
// "KeyboardOnly", "NoInputNoOutput", "KeyboardDisplay" (default).
//
// Requests carry a JsBluezRequest (address, passkey, uuid): answer with
// resolve(...) / reject(name) or defer(). Unanswered, a request is REJECTED
// (org.bluez.Error.Rejected) — pairing nobody approved never succeeds by
// default — except passkeyRequested / pinCodeRequested with a fixed
// `passkey` (>= 0) / `pinCode`.
//   passkeyRequested(request)               resolve(0..999999)
//   pinCodeRequested(request)               resolve("1..16 chars")  (legacy BR/EDR)
//   confirmationRequested(request)          resolve(true) accepts, any other
//   authorizationRequested(request)         value, and none at all, refuses
//   serviceAuthorizationRequested(request)  request.uuid
// Notices: passkeyDisplayed(address, passkey, entered),
// pinCodeDisplayed(address, pinCode), canceled(); released() when BlueZ
// drops the agent (active goes false).
//
// defaultAgent takes over from a desktop session's agent (GNOME/KDE) until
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

    // For the exported object.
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
