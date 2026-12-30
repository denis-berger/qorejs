#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>

class EventTracker;
class QHostInfo;

// QHostInfo's lookups. Each one in flight keeps the process. The script gets Promises, made around
// these functions in network-entrypoint.cpp.
//
// One per engine, its child: an engine that goes takes its lookups with it.
class JsHostInfo : public QObject {
    Q_OBJECT

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE explicit JsHostInfo(QObject* parent = nullptr) : QObject(parent) {}
    ~JsHostInfo() override;

    // resolve(array of addresses) or reject(Error).
    Q_INVOKABLE void lookup(const QString& name, QJSValue resolve, QJSValue reject);
    // resolve(host name) or reject(Error).
    Q_INVOKABLE void reverse(const QString& address, QJSValue resolve, QJSValue reject);

    // This machine's own, at once.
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
