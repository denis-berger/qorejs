#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>

class EventTracker;
class QHostInfo;

// Static-utility wrapper for QHostInfo — replaces Python `socket.gethostbyname`
// / `socket.gethostbyaddr` and Node `dns.lookup`/`dns.reverse`. Forward and
// reverse resolution are asynchronous: each call retains the EventTracker while
// in flight and resolves a Promise on completion. The Promise wrapping lives in
// a JS shim (network-entrypoint.cpp), same trick as QCryptographicHash.hash — V4
// doesn't dispatch static Q_INVOKABLEs through newQMetaObject().
//
// One instance per engine, its child: an engine that goes takes its lookups with
// it. The tracker pointer is thread_local, a Worker thread has its own (quirk #22).
class JsHostInfo : public QObject {
    Q_OBJECT

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE explicit JsHostInfo(QObject* parent = nullptr) : QObject(parent) {}
    ~JsHostInfo() override;

    // Forward DNS: resolve(arrayOfAddressStrings) / reject(Error). Wrapped into
    // a real Promise by the JS shim.
    Q_INVOKABLE void lookup(const QString& name, QJSValue resolve, QJSValue reject);
    // Reverse DNS: resolve(hostName) / reject(Error).
    Q_INVOKABLE void reverse(const QString& address, QJSValue resolve, QJSValue reject);

    // Synchronous, no network: this machine's names.
    Q_INVOKABLE QString localHostName() const;
    Q_INVOKABLE QString localDomainName() const;

private:
    // Looks `what` up and calls `resolve` with what `answer` makes of the result.
    template <typename Answer>
    void start(const QString& what, QJSValue resolve, QJSValue reject, Answer answer);
    void releaseTracker();

    static thread_local EventTracker* s_tracker;
    int m_retained = 0;     // lookups in flight
};
