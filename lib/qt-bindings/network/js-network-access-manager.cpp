#include "js-network-access-manager.h"
#include "event-tracker.h"
#include "js-network-request.h"
#include "js-network-reply-wrapper.h"

#include <QQmlEngine>

// -----------------------------------------------------------------------------

thread_local EventTracker* JsNetworkAccessManager::s_tracker = nullptr;
thread_local QQmlEngine*   JsNetworkAccessManager::s_engine  = nullptr;

// -----------------------------------------------------------------------------

JsNetworkAccessManager::JsNetworkAccessManager()
    : QNetworkAccessManager() {}

// -----------------------------------------------------------------------------

QNetworkRequest JsNetworkAccessManager::extractRequest(QObject* obj)
{
    auto* jsReq = qobject_cast<JsNetworkRequest*>(obj);
    if (jsReq)
        return jsReq->rawRequest();
    if (s_engine)
        s_engine->throwError(QJSValue::TypeError,
            QStringLiteral("QNetworkAccessManager: argument must be a QNetworkRequest"));
    return QNetworkRequest(); // invalid URL — callers check isValid()
}

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper* JsNetworkAccessManager::wrapReply(QNetworkReply* reply)
{
    if (!reply)
        return nullptr;
    // Parent wrapper to the reply so it is destroyed when QNAM cleans up.
    auto* wrapper = new JsNetworkReplyWrapper(reply, reply);
    QQmlEngine::setObjectOwnership(wrapper, QQmlEngine::CppOwnership);

    // A request in flight is a live resource, so the manager that owns it must
    // not be collectable — a script that keeps only the reply
    // (`nam.get(req).finished.connect(...)`) would otherwise have the NAM
    // reaped by V4 GC, taking every pending reply with it (see gc-pin.h).
    // Counted, not a flag: several requests may overlap on one manager.
    ++m_inFlight;
    m_gcPin.pin(this);
    const bool retained = (s_tracker != nullptr);
    if (retained)
        s_tracker->retain();
    connect(reply, &QNetworkReply::finished, this, [this, retained]() {
        if (retained && s_tracker)      // release only what this call retained
            s_tracker->release();
        if (--m_inFlight == 0)
            m_gcPin.unpin(this);
    });
    return wrapper;
}

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper* JsNetworkAccessManager::get(QObject* request)
{
    auto req = extractRequest(request);
    if (!req.url().isValid())
        return nullptr;
    return wrapReply(QNetworkAccessManager::get(req));
}

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper* JsNetworkAccessManager::post(QObject* request, const QByteArray& data)
{
    auto req = extractRequest(request);
    if (!req.url().isValid())
        return nullptr;
    return wrapReply(QNetworkAccessManager::post(req, data));
}

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper* JsNetworkAccessManager::put(QObject* request, const QByteArray& data)
{
    auto req = extractRequest(request);
    if (!req.url().isValid())
        return nullptr;
    return wrapReply(QNetworkAccessManager::put(req, data));
}

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper* JsNetworkAccessManager::deleteResource(QObject* request)
{
    auto req = extractRequest(request);
    if (!req.url().isValid())
        return nullptr;
    return wrapReply(QNetworkAccessManager::deleteResource(req));
}

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper* JsNetworkAccessManager::head(QObject* request)
{
    auto req = extractRequest(request);
    if (!req.url().isValid())
        return nullptr;
    return wrapReply(QNetworkAccessManager::head(req));
}
