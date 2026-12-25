#include "js-host-info.h"

#include "event-tracker.h"
#include "js-args.h"

#include <QHostAddress>
#include <QHostInfo>
#include <QQmlEngine>

thread_local EventTracker* JsHostInfo::s_tracker = nullptr;

JsHostInfo::~JsHostInfo()
{
    while (m_retained > 0)
        releaseTracker();
}

void JsHostInfo::releaseTracker()
{
    if (m_retained == 0)
        return;
    --m_retained;
    s_tracker->release();
}

template <typename Answer>
void JsHostInfo::start(const QString& what, QJSValue resolve, QJSValue reject, Answer answer)
{
    if (s_tracker) {
        s_tracker->retain();
        ++m_retained;
    }
    QHostInfo::lookupHost(what, this,
        [this, resolve, reject, answer](const QHostInfo& info) {
            if (QQmlEngine* engine = engineOf(this)) {
                if (info.error() == QHostInfo::NoError)
                    resolve.call({ answer(engine, info) });
                else
                    reject.call({ engine->newErrorObject(QJSValue::GenericError,
                                                         info.errorString()) });
            }
            releaseTracker();
        });
}

void JsHostInfo::lookup(const QString& name, QJSValue resolve, QJSValue reject)
{
    start(name, resolve, reject, [](QQmlEngine* engine, const QHostInfo& info) {
        const auto addrs = info.addresses();
        QJSValue arr = engine->newArray(quint32(addrs.size()));
        for (int i = 0; i < addrs.size(); ++i)
            arr.setProperty(quint32(i), addrs.at(i).toString());
        return arr;
    });
}

void JsHostInfo::reverse(const QString& address, QJSValue resolve, QJSValue reject)
{
    if (QHostAddress(address).isNull()) {
        if (QQmlEngine* engine = engineOf(this))
            reject.call({ engine->newErrorObject(QJSValue::TypeError,
                QStringLiteral("QHostInfo.reverse: invalid address '%1'").arg(address)) });
        return;
    }
    // QHostInfo::lookupHost with a literal IP performs the reverse (PTR) lookup;
    // hostName() comes back as the address itself when no PTR record exists.
    start(address, resolve, reject, [](QQmlEngine*, const QHostInfo& info) {
        return QJSValue(info.hostName());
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
