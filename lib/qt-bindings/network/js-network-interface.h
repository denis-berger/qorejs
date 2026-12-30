#pragma once

#include <QObject>
#include <QVariantList>

// QNetworkInterface's static functions, a singleton. They ask this machine only, at once.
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

    // The addresses of all interfaces.
    Q_INVOKABLE QVariantList allAddresses() const;
};
