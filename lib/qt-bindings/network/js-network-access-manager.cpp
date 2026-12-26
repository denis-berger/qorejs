#include "js-network-access-manager.h"
#include "event-tracker.h"
#include "js-args.h"
#include "js-network-request.h"
#include "js-network-reply-wrapper.h"

#include <QQmlEngine>

#include <memory>

// -----------------------------------------------------------------------------

thread_local EventTracker* JsNetworkAccessManager::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsNetworkAccessManager::JsNetworkAccessManager()
    : QNetworkAccessManager() {}

JsNetworkAccessManager::~JsNetworkAccessManager()
{
    // The base class would delete them too, but after our members are gone, and a
    // reply still in flight settles (see wrapReply) when it is destroyed.
    qDeleteAll(findChildren<QNetworkReply*>(Qt::FindDirectChildrenOnly));
}

// -----------------------------------------------------------------------------

std::optional<QNetworkRequest> JsNetworkAccessManager::extractRequest(QObject* obj)
{
    auto* jsReq = qobject_cast<JsNetworkRequest*>(obj);
    if (jsReq && jsReq->rawRequest().url().isValid())
        return jsReq->rawRequest();
    if (QQmlEngine* engine = engineOf(this))
        engine->throwError(QJSValue::TypeError, jsReq
            ? QStringLiteral("QNetworkAccessManager: the request has no valid URL")
            : QStringLiteral("QNetworkAccessManager: argument must be a QNetworkRequest"));
    return std::nullopt;
}

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper* JsNetworkAccessManager::wrapReply(QNetworkReply* reply)
{
    if (!reply)
        return nullptr;
    auto* wrapper = new JsNetworkReplyWrapper(reply);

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
    // Settle exactly ONCE per reply, on whichever comes first: `finished`, or the
    // reply being destroyed without ever emitting it (aborted during teardown,
    // or cleaned up by the manager). With only the `finished` path, such a reply
    // leaves m_inFlight permanently above zero — the manager stays pinned for
    // the process lifetime and the tracker's refcount never comes back down, so
    // the script never auto-quits.
    auto settled = std::make_shared<bool>(false);
    auto settle = [this, retained, settled]() {
        if (*settled)
            return;
        *settled = true;
        if (retained && s_tracker)      // release only what this call retained
            s_tracker->release();
        if (--m_inFlight == 0)
            m_gcPin.unpin(this);
    };
    // Connected after the wrapper forwarded the signal, so the script's handlers
    // have run by then.
    connect(reply, &QNetworkReply::finished, this, [settle, wrapper] {
        settle();
        wrapper->settled();
    });
    connect(reply, &QObject::destroyed, this, settle);
    return wrapper;
}

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper* JsNetworkAccessManager::get(QObject* request)
{
    const auto req = extractRequest(request);
    if (!req)
        return nullptr;
    return wrapReply(QNetworkAccessManager::get(*req));
}

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper* JsNetworkAccessManager::post(QObject* request, const QJSValue& data)
{
    const auto req = extractRequest(request);
    const auto body = req ? bytesArg(this, data) : std::nullopt;
    if (!body)
        return nullptr;
    return wrapReply(QNetworkAccessManager::post(*req, *body));
}

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper* JsNetworkAccessManager::put(QObject* request, const QJSValue& data)
{
    const auto req = extractRequest(request);
    const auto body = req ? bytesArg(this, data) : std::nullopt;
    if (!body)
        return nullptr;
    return wrapReply(QNetworkAccessManager::put(*req, *body));
}

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper* JsNetworkAccessManager::deleteResource(QObject* request)
{
    const auto req = extractRequest(request);
    if (!req)
        return nullptr;
    return wrapReply(QNetworkAccessManager::deleteResource(*req));
}

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper* JsNetworkAccessManager::head(QObject* request)
{
    const auto req = extractRequest(request);
    if (!req)
        return nullptr;
    return wrapReply(QNetworkAccessManager::head(*req));
}
