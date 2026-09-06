#pragma once

#include <QLowEnergyService>
#include <QObject>

#include "gc-pin.h"

class EventTracker;
class JsLowEnergyController;
class JsLowEnergyCharacteristic;
class JsLowEnergyDescriptor;

// QLowEnergyService wrapper (composition — it is a QObject we do not own a
// subclass relationship for; the raw Qt service object is parented to the
// CONTROLLER wrapper by createServiceObject). Enums mirrored with = Qt::X
// initializers (SslProtocol pattern) because composition gives no
// inheritance path for Q_ENUMs.
//
// Signal contract: Qt's characteristic/descriptor signals carry VALUE-TYPE
// arguments, which cannot cross to JS — this wrapper intercepts each one,
// re-looks-up the live characteristic/descriptor from its own service
// object, refreshes the cached handle, and re-emits with the HANDLE plus
// the QByteArray value (ArrayBuffer on the JS side). A signal handle is
// always === the characteristics()/descriptor() handle for the same uuid.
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
    Q_INVOKABLE void writeCharacteristic(JsLowEnergyCharacteristic* c,
                                         const QByteArray& value,
                                         int mode = WriteWithResponse);
    Q_INVOKABLE void readDescriptor(JsLowEnergyDescriptor* d);
    Q_INVOKABLE void writeDescriptor(JsLowEnergyDescriptor* d,
                                     const QByteArray& value);

    // C++-side handle caches (the characteristic back-pointer delegates here)
    JsLowEnergyCharacteristic* charHandle(const QBluetoothUuid& uuid);
    JsLowEnergyDescriptor* descHandle(const QBluetoothUuid& uuid);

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
    void retainTracker();
    void releaseTracker();

    QLowEnergyService* m_svc;   // parented to the controller wrapper
    QHash<QBluetoothUuid, JsLowEnergyCharacteristic*> m_chars;
    QHash<QBluetoothUuid, JsLowEnergyDescriptor*> m_descs;
    bool m_retained = false;
    GcPin m_gcPin;

    static thread_local EventTracker* s_tracker;
};
