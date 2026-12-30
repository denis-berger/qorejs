#pragma once

#include <QBluetoothUuid>
#include <QLowEnergyController>
#include <QObject>

#include "gc-pin.h"

class EventTracker;
class JsLowEnergyService;

// A QLowEnergyController, from Bluetooth.central(device). Qt's constructors are private, so this
// holds one: the enums are repeated and the signals passed on.
//
// mtu() is -1 on Linux: Qt does not have it from BlueZ.
class JsLowEnergyController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(LowEnergyController)
    QML_UNCREATABLE("LowEnergyController is created via Bluetooth.central(device)")

public:
    enum ControllerState {
        UnconnectedState = QLowEnergyController::UnconnectedState,
        ConnectingState  = QLowEnergyController::ConnectingState,
        ConnectedState   = QLowEnergyController::ConnectedState,
        DiscoveringState = QLowEnergyController::DiscoveringState,
        DiscoveredState  = QLowEnergyController::DiscoveredState,
        ClosingState     = QLowEnergyController::ClosingState,
        AdvertisingState = QLowEnergyController::AdvertisingState,
    };
    Q_ENUM(ControllerState)

    enum Error {
        NoError                   = QLowEnergyController::NoError,
        UnknownError              = QLowEnergyController::UnknownError,
        UnknownRemoteDeviceError  = QLowEnergyController::UnknownRemoteDeviceError,
        NetworkError              = QLowEnergyController::NetworkError,
        InvalidBluetoothAdapterError = QLowEnergyController::InvalidBluetoothAdapterError,
        ConnectionError           = QLowEnergyController::ConnectionError,
        AdvertisingError          = QLowEnergyController::AdvertisingError,
        RemoteHostClosedError     = QLowEnergyController::RemoteHostClosedError,
        AuthorizationError        = QLowEnergyController::AuthorizationError,
        MissingPermissionsError   = QLowEnergyController::MissingPermissionsError,
        RssiReadError             = QLowEnergyController::RssiReadError,
    };
    Q_ENUM(Error)

    enum RemoteAddressType {
        PublicAddress = QLowEnergyController::PublicAddress,
        RandomAddress = QLowEnergyController::RandomAddress,
    };
    Q_ENUM(RemoteAddressType)

    static void setTracker(EventTracker* t) { s_tracker = t; }

    JsLowEnergyController(const QBluetoothDeviceInfo& remote,
                          const QBluetoothAddress& adapter, QObject* parent = nullptr);
    ~JsLowEnergyController() override;

    Q_PROPERTY(int state READ state NOTIFY stateChanged)
    Q_PROPERTY(int error READ error NOTIFY errorOccurred)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorOccurred)
    Q_PROPERTY(QString remoteAddress READ remoteAddress CONSTANT)
    Q_PROPERTY(QString remoteName READ remoteName CONSTANT)
    Q_PROPERTY(int mtu READ mtu CONSTANT)   // -1 on Linux

    Q_INVOKABLE void connectToDevice();
    Q_INVOKABLE void disconnectFromDevice();
    Q_INVOKABLE void discoverServices();
    Q_INVOKABLE QStringList services() const;
    // The handle or null; the same one until the link ends. A service object of an ended
    // link is dead for good, so after a reconnect this makes a new one.
    Q_INVOKABLE QObject* createServiceObject(const QString& uuid);
    Q_INVOKABLE void setRemoteAddressType(int type);

    int state() const;
    int error() const;
    QString errorString() const;
    QString remoteAddress() const;
    QString remoteName() const;
    int mtu() const;

signals:
    void connected();
    void disconnected();
    void discoveryFinished();
    void serviceDiscovered(const QString& uuid);
    void stateChanged(int state);
    void errorOccurred(int error);

private:
    void retainTracker()  { m_alive.begin(this, s_tracker); }
    void releaseTracker() { m_alive.end(this, s_tracker); }
    void forgetServices();

    QLowEnergyController* m_ctrl;   // owned (unparented Qt factory result)
    QHash<QBluetoothUuid, JsLowEnergyService*> m_services;
    KeepAlive m_alive;          // unless it is in UnconnectedState

    static thread_local EventTracker* s_tracker;
};
