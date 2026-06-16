#include "js_network_access_manager.h"
#include "event_tracker.h"
#include "js_network_request.h"
#include "js_network_reply_wrapper.h"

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
    if (s_tracker) {
        s_tracker->retain();
        connect(reply, &QNetworkReply::finished, this, [this]() {
            if (s_tracker)
                s_tracker->release();
        });
    }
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
