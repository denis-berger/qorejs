#pragma once

#include <QObject>
#include <QVariantList>

// Static-utility wrapper for QNetworkInterface — replaces Node
// `os.networkInterfaces()` / Python `socket.if_nameindex` + `netifaces`.
// Enumeration is synchronous and local (no network I/O), so this needs no
// EventTracker. Registered as a singleton via newQObject() (like QSysInfo).
//
// Returns plain JS objects/arrays (QVariant auto-converts), so callers get a
// real Array — sidestepping V4 quirk #10 (QStringList isn't a JS Array).
class JsNetworkInterface : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE explicit JsNetworkInterface(QObject* parent = nullptr)
        : QObject(parent) {}

    // One object per interface:
    //   { name, humanReadableName, hardwareAddress, index, mtu,
    //     flags: { isUp, isRunning, canBroadcast, isLoopBack,
    //              isPointToPoint, canMulticast },
    //     addresses: [ { ip, netmask, broadcast, prefixLength } ] }
    Q_INVOKABLE QVariantList allInterfaces() const;

    // Flat list of every IP address assigned to any interface (strings).
    Q_INVOKABLE QVariantList allAddresses() const;
};
