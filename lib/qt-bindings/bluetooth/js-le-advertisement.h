#pragma once

#include <QDBusVirtualObject>
#include <QSet>
#include <QStringList>
#include <QVariantMap>

#include "js-bluez-object.h"

class JsLeAdvertisement;

// The exported org.bluez.LEAdvertisement1 object: Introspect, Properties
// (Get/GetAll from the element; Set only for TxPower, which BlueZ writes
// back) and Release.
class JsLeAdvertisementObject : public QDBusVirtualObject {
    Q_OBJECT
public:
    explicit JsLeAdvertisementObject(JsLeAdvertisement* owner);
    QString introspect(const QString& path) const override;
    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& conn) override;

private:
    JsLeAdvertisement* m_owner;
};

// LEAdvertisement — a BLE advertisement (beacon, legacy or extended incl.
// LE Coded) straight through BlueZ D-Bus. Qt's advertiser has no PHY, no
// service data and no raw AD data. Not a Qt class: the properties ARE
// BlueZ's LEAdvertisement1 properties, lowerCamel for QML (BlueZ's
// advertising API doc is the manual). Same rules as lib/bluez-advertisement.js
// (plans/025-bluetooth.md, beacons).
//
//   LEAdvertisement {
//       secondaryChannel: "Coded"
//       manufacturerData: ({ 0xffff: [0x71, 0x6f, n] })   // bytes: array / ArrayBuffer / hex
//       active: true
//   }
//
// `active` / `registered` / errorOccurred: JsBluezObject. A property
// counts once ASSIGNED (D-Bus has no "absent" value; an empty
// secondaryChannel / localName counts as absent) and changes while
// registered go out as one PropertiesChanged per event-loop turn — a binding
// IS the live update.
//
// type defaults to "peripheral" (connectable): every update makes BlueZ
// re-add the set, and a "broadcast" one then gets a new random address —
// a changing payload would look like a new device per update. Extended
// (secondaryChannel set) + localName / "local-name" is refused: the name
// moves to a scan response LE Coded scanners never request.
class JsLeAdvertisement : public JsBluezObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(LEAdvertisement)

    Q_PROPERTY(QString type READ type WRITE setType NOTIFY advertisementChanged)
    Q_PROPERTY(QStringList serviceUuids READ serviceUuids WRITE setServiceUuids NOTIFY advertisementChanged)
    Q_PROPERTY(QVariantMap manufacturerData READ manufacturerData WRITE setManufacturerData NOTIFY advertisementChanged)
    Q_PROPERTY(QStringList solicitUuids READ solicitUuids WRITE setSolicitUuids NOTIFY advertisementChanged)
    Q_PROPERTY(QVariantMap serviceData READ serviceData WRITE setServiceData NOTIFY advertisementChanged)
    Q_PROPERTY(QVariantMap data READ data WRITE setData NOTIFY advertisementChanged)
    Q_PROPERTY(bool discoverable READ discoverable WRITE setDiscoverable NOTIFY advertisementChanged)
    Q_PROPERTY(int discoverableTimeout READ discoverableTimeout WRITE setDiscoverableTimeout NOTIFY advertisementChanged)
    Q_PROPERTY(QStringList includes READ includes WRITE setIncludes NOTIFY advertisementChanged)
    Q_PROPERTY(QString localName READ localName WRITE setLocalName NOTIFY advertisementChanged)
    Q_PROPERTY(int appearance READ appearance WRITE setAppearance NOTIFY advertisementChanged)
    Q_PROPERTY(int duration READ duration WRITE setDuration NOTIFY advertisementChanged)
    Q_PROPERTY(int timeout READ timeout WRITE setTimeout NOTIFY advertisementChanged)
    Q_PROPERTY(QString secondaryChannel READ secondaryChannel WRITE setSecondaryChannel NOTIFY advertisementChanged)
    Q_PROPERTY(int minInterval READ minInterval WRITE setMinInterval NOTIFY advertisementChanged)
    Q_PROPERTY(int maxInterval READ maxInterval WRITE setMaxInterval NOTIFY advertisementChanged)
    Q_PROPERTY(int txPower READ txPower WRITE setTxPower NOTIFY advertisementChanged)

public:
    Q_INVOKABLE explicit JsLeAdvertisement(QObject* parent = nullptr);
    ~JsLeAdvertisement() override;

    QString type() const { return m_type; }
    void setType(const QString& v);
    QStringList serviceUuids() const { return m_serviceUuids; }
    void setServiceUuids(const QStringList& v);
    QVariantMap manufacturerData() const { return m_manufacturerData; }
    void setManufacturerData(const QVariantMap& v);
    QStringList solicitUuids() const { return m_solicitUuids; }
    void setSolicitUuids(const QStringList& v);
    QVariantMap serviceData() const { return m_serviceData; }
    void setServiceData(const QVariantMap& v);
    QVariantMap data() const { return m_data; }
    void setData(const QVariantMap& v);
    bool discoverable() const { return m_discoverable; }
    void setDiscoverable(bool v);
    int discoverableTimeout() const { return m_discoverableTimeout; }
    void setDiscoverableTimeout(int v);
    QStringList includes() const { return m_includes; }
    void setIncludes(const QStringList& v);
    QString localName() const { return m_localName; }
    void setLocalName(const QString& v);
    int appearance() const { return m_appearance; }
    void setAppearance(int v);
    int duration() const { return m_duration; }
    void setDuration(int v);
    int timeout() const { return m_timeout; }
    void setTimeout(int v);
    QString secondaryChannel() const { return m_secondaryChannel; }
    void setSecondaryChannel(const QString& v);
    int minInterval() const { return m_minInterval; }
    void setMinInterval(int v);
    int maxInterval() const { return m_maxInterval; }
    void setMaxInterval(int v);
    int txPower() const { return m_txPower; }
    void setTxPower(int v);

    // For the exported object.
    bool encodeAll(QVariantMap* out, QString* err) const;
    bool encodeOne(const QString& name, QVariant* out, QString* err) const;
    QString introspectXml() const;
    void bluezSetTxPower(int v);
    void handleRelease();

signals:
    void advertisementChanged();

protected:
    QString validate() const override;
    bool exportObjects(QString* err) override;
    void unexportObjects() override;
    QList<QDBusMessage> registerCalls() const override;
    QDBusMessage unregisterCall() const override;
    void stateChanged() override;

private:
    void touch(const char* bluezName);
    void flushChanges();
    bool isPresent(const QString& name) const;

    bool m_flushQueued = false;
    QSet<QString> m_present;         // BlueZ names assigned so far
    QStringList m_dirty;             // changed while registered, not yet sent
    JsLeAdvertisementObject* m_object = nullptr;

    QString m_type = QStringLiteral("peripheral");
    QStringList m_serviceUuids;
    QVariantMap m_manufacturerData;
    QStringList m_solicitUuids;
    QVariantMap m_serviceData;
    QVariantMap m_data;
    bool m_discoverable = false;
    int m_discoverableTimeout = 0;
    QStringList m_includes;
    QString m_localName;
    int m_appearance = 0;
    int m_duration = 0;
    int m_timeout = 0;
    QString m_secondaryChannel;
    int m_minInterval = 0;
    int m_maxInterval = 0;
    int m_txPower = 0;
};
