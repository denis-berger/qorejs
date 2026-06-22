#include "js-host-info.h"

#include "event-tracker.h"

#include <QHostAddress>
#include <QHostInfo>
#include <QQmlEngine>

thread_local EventTracker* JsHostInfo::s_tracker = nullptr;
thread_local QQmlEngine*   JsHostInfo::s_engine  = nullptr;

void JsHostInfo::lookup(const QString& name, QJSValue resolve, QJSValue reject)
{
    if (s_tracker)
        s_tracker->retain();

    // Tie the lookup's lifetime to the engine so a still-pending callback never
    // fires after teardown.
    QObject* ctx = s_engine ? static_cast<QObject*>(s_engine) : this;
    QHostInfo::lookupHost(name, ctx,
        [resolve, reject](const QHostInfo& info) mutable {
            if (info.error() == QHostInfo::NoError) {
                const auto addrs = info.addresses();
                QJSValue arr = s_engine->newArray(quint32(addrs.size()));
                for (int i = 0; i < addrs.size(); ++i)
                    arr.setProperty(quint32(i), addrs.at(i).toString());
                resolve.call({ arr });
            } else {
                reject.call({ s_engine->newErrorObject(QJSValue::GenericError,
                                                       info.errorString()) });
            }
            if (s_tracker)
                s_tracker->release();
        });
}

void JsHostInfo::reverse(const QString& address, QJSValue resolve, QJSValue reject)
{
    QHostAddress addr(address);
    if (addr.isNull()) {
        reject.call({ s_engine->newErrorObject(QJSValue::TypeError,
            QStringLiteral("QHostInfo.reverse: invalid address '%1'").arg(address)) });
        return;
    }

    if (s_tracker)
        s_tracker->retain();

    QObject* ctx = s_engine ? static_cast<QObject*>(s_engine) : this;
    // QHostInfo::lookupHost with a literal IP performs the reverse (PTR) lookup;
    // hostName() comes back as the address itself when no PTR record exists.
    QHostInfo::lookupHost(address, ctx,
        [resolve, reject](const QHostInfo& info) mutable {
            if (info.error() == QHostInfo::NoError)
                resolve.call({ info.hostName() });
            else
                reject.call({ s_engine->newErrorObject(QJSValue::GenericError,
                                                       info.errorString()) });
            if (s_tracker)
                s_tracker->release();
        });
}

QString JsHostInfo::localHostName() const
{
    return QHostInfo::localHostName();
}

QString JsHostInfo::localDomainName() const
{
    return QHostInfo::localDomainName();
}
