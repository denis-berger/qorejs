#pragma once

#include <QNetworkAccessManager>
#include <QtQmlIntegration>
#include <QNetworkReply>
#include <QNetworkRequest>

#include "js-network-reply-wrapper.h"
#include "gc-pin.h"

class EventTracker;
class JsNetworkRequest;
class QQmlEngine;

// JS-facing QNetworkAccessManager wrapper. Returns raw QNetworkReply*
// which V4 handles natively (slots, properties, signals accessible).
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
    static void setEngine(QQmlEngine* e)    { s_engine = e; }

    Q_INVOKABLE JsNetworkAccessManager();
    ~JsNetworkAccessManager() override;

    Q_INVOKABLE JsNetworkReplyWrapper* get(QObject* request);
    Q_INVOKABLE JsNetworkReplyWrapper* post(QObject* request, const QByteArray& data);
    Q_INVOKABLE JsNetworkReplyWrapper* put(QObject* request, const QByteArray& data);
    Q_INVOKABLE JsNetworkReplyWrapper* deleteResource(QObject* request);
    Q_INVOKABLE JsNetworkReplyWrapper* head(QObject* request);

private:
    // Returns an invalid QNetworkRequest (empty URL) and throws TypeError
    // via s_engine if obj is not a JsNetworkRequest. Callers check isValid().
    QNetworkRequest extractRequest(QObject* obj);
    JsNetworkReplyWrapper* wrapReply(QNetworkReply* reply);

    int   m_inFlight = 0;       // pending replies on this manager
    GcPin m_gcPin;              // not collectable while a request is in flight

    static thread_local EventTracker* s_tracker;
    static thread_local QQmlEngine*   s_engine;
};
