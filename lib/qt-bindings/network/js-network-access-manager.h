#pragma once

#include <QNetworkAccessManager>
#include <QtQmlIntegration>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <optional>

#include "js-network-reply-wrapper.h"
#include "gc-pin.h"

class EventTracker;
class JsNetworkRequest;

// JS-facing QNetworkAccessManager wrapper. Returns each reply in a
// JsNetworkReplyWrapper, which the script owns once the reply is finished.
// Retains the EventTracker per pending reply so the event loop stays
// alive even for scripts using raw .connect() instead of signalToPromise.
class JsNetworkAccessManager : public QNetworkAccessManager {
    Q_OBJECT
    QML_NAMED_ELEMENT(NetworkAccessManager)

public:
    enum Operation {
        HeadOperation    = QNetworkAccessManager::HeadOperation,
        GetOperation     = QNetworkAccessManager::GetOperation,
        PutOperation     = QNetworkAccessManager::PutOperation,
        PostOperation    = QNetworkAccessManager::PostOperation,
        DeleteOperation  = QNetworkAccessManager::DeleteOperation,
        CustomOperation  = QNetworkAccessManager::CustomOperation,
    };
    Q_ENUM(Operation)

    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsNetworkAccessManager();
    ~JsNetworkAccessManager() override;

    Q_INVOKABLE JsNetworkReplyWrapper* get(QObject* request);
    Q_INVOKABLE JsNetworkReplyWrapper* post(QObject* request, const QByteArray& data);
    Q_INVOKABLE JsNetworkReplyWrapper* put(QObject* request, const QByteArray& data);
    Q_INVOKABLE JsNetworkReplyWrapper* deleteResource(QObject* request);
    Q_INVOKABLE JsNetworkReplyWrapper* head(QObject* request);

private:
    // Throws a TypeError unless obj is a JsNetworkRequest with a valid URL.
    std::optional<QNetworkRequest> extractRequest(QObject* obj);
    JsNetworkReplyWrapper* wrapReply(QNetworkReply* reply);

    int   m_inFlight = 0;       // pending replies on this manager
    GcPin m_gcPin;              // not collectable while a request is in flight

    static thread_local EventTracker* s_tracker;
};
