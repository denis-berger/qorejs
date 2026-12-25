#pragma once

#include <QLowEnergyDescriptor>
#include <QObject>

// Handle for one GATT descriptor (value type wrapped as a QObject member,
// value-type rule), one per descriptor, kept by its JsLowEnergyService.
class JsLowEnergyDescriptor : public QObject {
    Q_OBJECT
    // Q_PROPERTY: a plain getter is invisible on a returned QObject* (quirk #16).
    Q_PROPERTY(QString uuid READ uuid CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(bool valid READ isValid CONSTANT)
    Q_PROPERTY(QByteArray value READ value NOTIFY valueChanged)

public:
    JsLowEnergyDescriptor(const QLowEnergyDescriptor& d, QObject* parent);

    void refresh(const QByteArray& value);
    const QLowEnergyDescriptor& lowEnergyDescriptor() const { return m_desc; }

    QString uuid() const;
    QString name() const;
    bool    isValid() const;
    QByteArray value() const;   // crosses to JS as ArrayBuffer

    Q_INVOKABLE int type() const;   // QBluetoothUuid::DescriptorType

signals:
    void valueChanged();

private:
    QLowEnergyDescriptor m_desc;
    QByteArray m_value;   // last reported value (signal or lookup)
};
