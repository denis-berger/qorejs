#pragma once

#include <QLowEnergyCharacteristic>
#include <QObject>

class JsLowEnergyService;
class JsLowEnergyDescriptor;

// Handle for one GATT characteristic (value type wrapped as a QObject
// member — value-type rule). Cached by uuid inside JsLowEnergyService so a
// characteristicChanged handle === characteristics() handle; the service
// refreshes the member from its own live lookup before every re-emission
// (a value-type copy taken at discovery would go stale).
//
// Named property-flags mirror QLowEnergyCharacteristic::PropertyType bits
// (readable=Read, writable=Write, writeNoResponse=WriteNoResponse,
// notifiable=Notify, indicating=Indicate); properties() returns the raw
// Qt flags int.
class JsLowEnergyCharacteristic : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString uuid READ uuid CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(bool valid READ isValid CONSTANT)
    Q_PROPERTY(QByteArray value READ value NOTIFY valueChanged)
    Q_PROPERTY(bool readable READ readable CONSTANT)
    Q_PROPERTY(bool writable READ writable CONSTANT)
    Q_PROPERTY(bool writeNoResponse READ writeNoResponse CONSTANT)
    Q_PROPERTY(bool notifiable READ notifiable CONSTANT)
    Q_PROPERTY(bool indicating READ indicating CONSTANT)

public:
    explicit JsLowEnergyCharacteristic(const QLowEnergyCharacteristic& c,
                                       JsLowEnergyService* service,
                                       QObject* parent = nullptr);

    void refresh(const QLowEnergyCharacteristic& c, const QByteArray& value);

    QString uuid() const;
    QString name() const;
    bool    isValid() const;
    QByteArray value() const;

    bool readable() const;
    bool writable() const;
    bool writeNoResponse() const;
    bool notifiable() const;
    bool indicating() const;

    Q_INVOKABLE int properties() const;
    // Delegate to the owning service's handle caches (same handles).
    Q_INVOKABLE QVariantList descriptors() const;
    Q_INVOKABLE QObject* descriptor(const QString& uuid) const;
    Q_INVOKABLE QObject* cccd() const;   // clientCharacteristicConfiguration()

signals:
    void valueChanged();

private:
    QLowEnergyCharacteristic m_char;
    QByteArray m_value;   // last reported value
    JsLowEnergyService* m_service;
};
