#include "js-network-interface.h"

#include <QHostAddress>
#include <QNetworkInterface>

QVariantList JsNetworkInterface::allInterfaces() const
{
    QVariantList out;
    const auto ifaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& ni : ifaces) {
        const auto f = ni.flags();
        QVariantMap flags{
            { "isUp",           bool(f & QNetworkInterface::IsUp) },
            { "isRunning",      bool(f & QNetworkInterface::IsRunning) },
            { "canBroadcast",   bool(f & QNetworkInterface::CanBroadcast) },
            { "isLoopBack",     bool(f & QNetworkInterface::IsLoopBack) },
            { "isPointToPoint", bool(f & QNetworkInterface::IsPointToPoint) },
            { "canMulticast",   bool(f & QNetworkInterface::CanMulticast) },
        };

        QVariantList addrs;
        const auto entries = ni.addressEntries();
        for (const QNetworkAddressEntry& e : entries) {
            addrs.append(QVariantMap{
                { "ip",           e.ip().toString() },
                { "netmask",      e.netmask().toString() },
                { "broadcast",    e.broadcast().toString() },
                { "prefixLength", e.prefixLength() },
            });
        }

        out.append(QVariantMap{
            { "name",              ni.name() },
            { "humanReadableName", ni.humanReadableName() },
            { "hardwareAddress",   ni.hardwareAddress() },
            { "index",             ni.index() },
            { "mtu",               ni.maximumTransmissionUnit() },
            { "flags",             flags },
            { "addresses",         addrs },
        });
    }
    return out;
}

QVariantList JsNetworkInterface::allAddresses() const
{
    QVariantList out;
    const auto addrs = QNetworkInterface::allAddresses();
    for (const QHostAddress& a : addrs)
        out.append(a.toString());
    return out;
}
