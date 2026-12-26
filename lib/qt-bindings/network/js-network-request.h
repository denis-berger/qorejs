#pragma once

#include <QNetworkRequest>
#include <QtQmlIntegration>
#include <QObject>

#include "js-args.h"

// Value-type wrapper for QNetworkRequest (not a QObject — use
// QObject-with-member pattern, same as JsUrl / JsDir).
class JsNetworkRequest : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(NetworkRequest)

public:
    Q_INVOKABLE JsNetworkRequest() : QObject(nullptr) {}
    Q_INVOKABLE explicit JsNetworkRequest(const QString& url)
        : QObject(nullptr), m_req(QUrl(url)) {}

    Q_INVOKABLE void setUrl(const QString& url) { m_req.setUrl(QUrl(url)); }
    Q_INVOKABLE QString url() const             { return m_req.url().toString(); }

    Q_INVOKABLE void setHeader(int header, const QVariant& value) {
        m_req.setHeader(QNetworkRequest::KnownHeaders(header), value);
    }
    Q_INVOKABLE QVariant header(int header) const {
        return m_req.header(QNetworkRequest::KnownHeaders(header));
    }

    Q_INVOKABLE void setRawHeader(const QString& name, const QJSValue& value) {
        if (const auto bytes = bytesArg(this, value))
            m_req.setRawHeader(name.toUtf8(), *bytes);
    }
    Q_INVOKABLE QByteArray rawHeader(const QString& name) const {
        return toScript(m_req.rawHeader(name.toUtf8()));
    }
    Q_INVOKABLE bool hasRawHeader(const QString& name) const {
        return m_req.hasRawHeader(name.toUtf8());
    }

    enum KnownHeaders {
        ContentTypeHeader        = QNetworkRequest::ContentTypeHeader,
        ContentLengthHeader      = QNetworkRequest::ContentLengthHeader,
        LocationHeader           = QNetworkRequest::LocationHeader,
        LastModifiedHeader       = QNetworkRequest::LastModifiedHeader,
        CookieHeader             = QNetworkRequest::CookieHeader,
        SetCookieHeader          = QNetworkRequest::SetCookieHeader,
        ContentDispositionHeader = QNetworkRequest::ContentDispositionHeader,
        UserAgentHeader          = QNetworkRequest::UserAgentHeader,
        ServerHeader             = QNetworkRequest::ServerHeader,
        IfModifiedSinceHeader    = QNetworkRequest::IfModifiedSinceHeader,
        ETagHeader               = QNetworkRequest::ETagHeader,
        IfMatchHeader            = QNetworkRequest::IfMatchHeader,
        IfNoneMatchHeader        = QNetworkRequest::IfNoneMatchHeader,
    };
    Q_ENUM(KnownHeaders)

    // Allow JsNetworkAccessManager to extract the inner request.
    const QNetworkRequest& rawRequest() const { return m_req; }

private:
    QNetworkRequest m_req;
};
