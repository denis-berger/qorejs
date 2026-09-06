#pragma once

#include <QLowEnergyDescriptor>
#include <QObject>

// Handle for one GATT descriptor (value type wrapped as a QObject member —
// value-type rule). Cached by uuid inside JsLowEnergyService so a
// descriptorWritten signal handle === descriptor() handle. The service
// refreshes the member before every re-emission.
class JsLowEnergyDescriptor : public QObject {
    Q_OBJECT

public:
    explicit JsLowEnergyDescriptor(const QLowEnergyDescriptor& d,
                                   QObject* parent = nullptr);

    void refresh(const QLowEnergyDescriptor& d, const QByteArray& value);

    QString uuid() const;
    QString name() const;
    bool    isValid() const;
    QByteArray value() const;   // crosses to JS as ArrayBuffer

    Q_INVOKABLE int type() const;   // QBluetoothUuid::DescriptorType

private:
    QLowEnergyDescriptor m_desc;
    QByteArray m_value;   // last reported value (signal or lookup)
};
