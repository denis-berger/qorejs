#pragma once

#include <QByteArray>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>
#include <QPointer>
#include <QQmlListProperty>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>
#include <QtQmlIntegration>

#include "gatt-children.h"

class JsBluezRequest;
class JsGattCharacteristic;
class JsGattService;

// The pieces of a GattServer: BlueZ's GattService1, GattCharacteristic1 and GattDescriptor1. How to
// use them: docs/qorejs/06-qore-namespace.md, "GATT server". The tree (uuids, flags, children) is
// read when the server registers; `value` stays live.

// What a characteristic and a descriptor share. Without an answer readRequested(request) serves
// `value`, and writeRequested(request) stores the bytes there. An answer to a read is the whole
// value, the offset is applied here. With request.prepareAuthorize BlueZ only asks, and the write
// itself follows.
class JsGattAttribute : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString uuid READ uuid WRITE setUuid NOTIFY uuidChanged)
    Q_PROPERTY(QStringList flags READ flags WRITE setFlags NOTIFY flagsChanged)
    Q_PROPERTY(QVariant value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)

public:
    explicit JsGattAttribute(QObject* parent = nullptr) : QObject(parent) {}

    QString uuid() const { return m_uuid; }
    void setUuid(const QString& u);
    QStringList flags() const { return m_flags; }
    void setFlags(const QStringList& f);
    QVariant value() const { return QVariant(m_value); }
    void setValue(const QVariant& v);
    QString path() const { return m_path; }

    QByteArray bytes() const { return m_value; }
    // Called by the server.
    void attach(const QString& path, const QDBusConnection& conn);
    void detach();
    bool isAttached() const { return m_attached; }

    virtual QString interfaceName() const { return QString(); }
    virtual QVariantMap dbusProperties() const;
    virtual bool handleCall(const QDBusMessage& msg, const QDBusConnection& conn);

signals:
    void uuidChanged();
    void flagsChanged();
    void valueChanged();
    void pathChanged();
    void readRequested(JsBluezRequest* request);
    void writeRequested(JsBluezRequest* request);

protected:
    virtual void valueStored() {}       // after setValue
    void emitPropertiesChanged(const QVariantMap& changed);

    QString m_uuid;
    QStringList m_flags { QStringLiteral("read") };
    QByteArray m_value;
    QString m_path;
    bool m_attached = false;
    QDBusConnection m_conn { QString() };
};

class JsGattDescriptor : public JsGattAttribute {
    Q_OBJECT
    QML_NAMED_ELEMENT(GattDescriptor)
public:
    Q_INVOKABLE explicit JsGattDescriptor(QObject* parent = nullptr);
    QString interfaceName() const override;
    QVariantMap dbusProperties() const override;
    void setCharacteristic(JsGattCharacteristic* c);

private:
    QPointer<JsGattCharacteristic> m_characteristic;
};

// While a central is subscribed (`notifying`) every change of `value` goes out as a notification or
// an indication. BlueZ adds the descriptor 0x2902 for that itself.
class JsGattCharacteristic : public JsGattAttribute {
    Q_OBJECT
    QML_NAMED_ELEMENT(GattCharacteristic)
    Q_PROPERTY(bool notifying READ notifying NOTIFY notifyingChanged)
    Q_PROPERTY(QQmlListProperty<JsGattDescriptor> descriptors READ descriptors)
    Q_CLASSINFO("DefaultProperty", "descriptors")

public:
    Q_INVOKABLE explicit JsGattCharacteristic(QObject* parent = nullptr);

    bool notifying() const { return m_notifying; }
    QQmlListProperty<JsGattDescriptor> descriptors();
    const QList<JsGattDescriptor*>& descriptorList() const { return m_descriptors.list(); }
    void setService(JsGattService* s);

    // Stores `value`, if given, and sends it even when it is the same. False when nobody is
    // subscribed.
    Q_INVOKABLE bool notify(const QVariant& value = QVariant());
    Q_INVOKABLE void addDescriptor(JsGattDescriptor* descriptor);

    QString interfaceName() const override;
    QVariantMap dbusProperties() const override;
    bool handleCall(const QDBusMessage& msg, const QDBusConnection& conn) override;
    void detachTree();
    // No central is subscribed any more, and there is nobody to tell.
    void endSubscription();

signals:
    void notifyingChanged();

protected:
    void valueStored() override;

private:
    void setNotifying(bool on);

    bool m_notifying = false;
    GattChildren<JsGattDescriptor> m_descriptors { this };
    QPointer<JsGattService> m_service;
};

class JsGattService : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(GattService)
    Q_PROPERTY(QString uuid READ uuid WRITE setUuid NOTIFY uuidChanged)
    Q_PROPERTY(bool primary READ primary WRITE setPrimary NOTIFY primaryChanged)
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(QQmlListProperty<JsGattCharacteristic> characteristics READ characteristics)
    Q_CLASSINFO("DefaultProperty", "characteristics")

public:
    Q_INVOKABLE explicit JsGattService(QObject* parent = nullptr);

    QString uuid() const { return m_uuid; }
    void setUuid(const QString& u);
    bool primary() const { return m_primary; }
    void setPrimary(bool p);
    QString path() const { return m_path; }
    QQmlListProperty<JsGattCharacteristic> characteristics();
    const QList<JsGattCharacteristic*>& characteristicList() const { return m_characteristics.list(); }
    Q_INVOKABLE void addCharacteristic(JsGattCharacteristic* characteristic);

    void setPath(const QString& p);
    QVariantMap dbusProperties() const;

signals:
    void uuidChanged();
    void primaryChanged();
    void pathChanged();

private:
    QString m_uuid;
    bool m_primary = true;
    QString m_path;
    GattChildren<JsGattCharacteristic> m_characteristics { this };
};
