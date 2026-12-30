#pragma once

#include <QJSValue>
#include <QLowEnergyService>
#include <QObject>

#include "gc-pin.h"

class EventTracker;
class JsLowEnergyController;
class JsLowEnergyCharacteristic;
class JsLowEnergyDescriptor;

// A QLowEnergyService, from a controller. Only that can make one, so this holds it and repeats the
// enums.
//
// Qt's signals carry value types, which cannot cross to JS; they are emitted again with a handle and
// the value. There is one handle per characteristic and per descriptor, the one that
// characteristics() and descriptors() give. Never look one up by its UUID alone: every
// characteristic that notifies has a CCCD of the same one.
class JsLowEnergyService : public QObject {
    Q_OBJECT

public:
    enum ServiceState {
        InvalidService        = QLowEnergyService::InvalidService,
        RemoteService         = QLowEnergyService::RemoteService,
        RemoteServiceDiscovering = QLowEnergyService::RemoteServiceDiscovering,
        RemoteServiceDiscovered  = QLowEnergyService::RemoteServiceDiscovered,
        LocalService          = QLowEnergyService::LocalService,
    };
    Q_ENUM(ServiceState)

    enum ServiceError {
        NoError                = QLowEnergyService::NoError,
        OperationError         = QLowEnergyService::OperationError,
        CharacteristicWriteError = QLowEnergyService::CharacteristicWriteError,
        DescriptorWriteError   = QLowEnergyService::DescriptorWriteError,
        UnknownError           = QLowEnergyService::UnknownError,
        CharacteristicReadError = QLowEnergyService::CharacteristicReadError,
        DescriptorReadError    = QLowEnergyService::DescriptorReadError,
    };
    Q_ENUM(ServiceError)

    enum WriteMode {
        WriteWithResponse    = QLowEnergyService::WriteWithResponse,
        WriteWithoutResponse = QLowEnergyService::WriteWithoutResponse,
        WriteSigned          = QLowEnergyService::WriteSigned,
    };
    Q_ENUM(WriteMode)

    enum DiscoveryMode {
        FullDiscovery      = QLowEnergyService::FullDiscovery,
        SkipValueDiscovery = QLowEnergyService::SkipValueDiscovery,
    };
    Q_ENUM(DiscoveryMode)

    static void setTracker(EventTracker* t) { s_tracker = t; }

    JsLowEnergyService(QLowEnergyService* svc, JsLowEnergyController* owner);
    ~JsLowEnergyService() override;

    Q_PROPERTY(int state READ state NOTIFY stateChanged)
    Q_PROPERTY(int error READ error NOTIFY errorOccurred)
    Q_PROPERTY(QString uuid READ uuid CONSTANT)
    Q_PROPERTY(QString name READ serviceName CONSTANT)

    Q_INVOKABLE void discoverDetails(int mode = FullDiscovery);
    Q_INVOKABLE QVariantList characteristics() const;         // handles
    Q_INVOKABLE QObject* characteristic(const QString& uuid);  // handle or null
    Q_INVOKABLE void readCharacteristic(JsLowEnergyCharacteristic* c);
    // `value`: an ArrayBuffer, a typed array, an array of byte values or a string; else a TypeError.
    Q_INVOKABLE void writeCharacteristic(JsLowEnergyCharacteristic* c,
                                         const QJSValue& value,
                                         int mode = WriteWithResponse);
    Q_INVOKABLE void readDescriptor(JsLowEnergyDescriptor* d);
    Q_INVOKABLE void writeDescriptor(JsLowEnergyDescriptor* d, const QJSValue& value);

    // The handle of a characteristic or descriptor of this service, made on first use; null for an
    // invalid one.
    JsLowEnergyCharacteristic* handleOf(const QLowEnergyCharacteristic& c);
    JsLowEnergyDescriptor* handleOf(const QLowEnergyDescriptor& d);

    int state() const;
    int error() const;
    QString uuid() const;
    QString serviceName() const;

signals:
    void characteristicRead(JsLowEnergyCharacteristic* c, const QByteArray& value);
    void characteristicWritten(JsLowEnergyCharacteristic* c, const QByteArray& value);
    void characteristicChanged(JsLowEnergyCharacteristic* c, const QByteArray& value);
    void descriptorRead(JsLowEnergyDescriptor* d, const QByteArray& value);
    void descriptorWritten(JsLowEnergyDescriptor* d, const QByteArray& value);
    void stateChanged(int state);
    void errorOccurred(int error);

private:
    void retainTracker()  { m_alive.begin(this, s_tracker); }
    void releaseTracker() { m_alive.end(this, s_tracker); }

    QLowEnergyService* m_svc;   // a child of this
    QList<JsLowEnergyCharacteristic*> m_chars;
    QList<JsLowEnergyDescriptor*> m_descs;
    KeepAlive m_alive;          // while discoverDetails() runs

    static thread_local EventTracker* s_tracker;
};
