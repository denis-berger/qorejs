#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>

class EventTracker;
class QQmlEngine;

// Static-utility wrapper for QHostInfo — replaces Python `socket.gethostbyname`
// / `socket.gethostbyaddr` and Node `dns.lookup`/`dns.reverse`. Forward and
// reverse resolution are asynchronous: each call retains the EventTracker while
// in flight and resolves a Promise on completion. The Promise wrapping lives in
// a JS shim (register-all.cpp), same trick as QCryptographicHash.hash — V4
// doesn't dispatch static Q_INVOKABLEs through newQMetaObject().
//
// thread_local tracker/engine pointers: a Worker thread runs its own engine +
// tracker (quirk #22).
class JsHostInfo : public QObject {
    Q_OBJECT

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }
    static void setEngine(QQmlEngine* e)    { s_engine = e; }

    Q_INVOKABLE explicit JsHostInfo(QObject* parent = nullptr) : QObject(parent) {}

    // Forward DNS: resolve(arrayOfAddressStrings) / reject(Error). Wrapped into
    // a real Promise by the JS shim.
    Q_INVOKABLE void lookup(const QString& name, QJSValue resolve, QJSValue reject);
    // Reverse DNS: resolve(hostName) / reject(Error).
    Q_INVOKABLE void reverse(const QString& address, QJSValue resolve, QJSValue reject);

    // Synchronous, no network: this machine's names.
    Q_INVOKABLE QString localHostName() const;
    Q_INVOKABLE QString localDomainName() const;

private:
    static thread_local EventTracker* s_tracker;
    static thread_local QQmlEngine*   s_engine;
};
