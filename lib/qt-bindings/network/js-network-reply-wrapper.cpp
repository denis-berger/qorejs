#include "js-network-reply-wrapper.h"

#include "gc-pin.h"

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper::JsNetworkReplyWrapper(QNetworkReply* reply)
    : QObject(reply)
    , m_reply(reply)
{
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
    connect(reply, &QNetworkReply::finished,
            this, &JsNetworkReplyWrapper::finished);
    connect(reply, &QNetworkReply::errorOccurred,
            this, [this](QNetworkReply::NetworkError e) {
                emit errorOccurred(int(e));
            });
    connect(reply, &QNetworkReply::readyRead,
            this, &JsNetworkReplyWrapper::readyRead);
    connect(reply, &QNetworkReply::downloadProgress,
            this, &JsNetworkReplyWrapper::downloadProgress);
}

// -----------------------------------------------------------------------------

void JsNetworkReplyWrapper::settled()
{
    handToScript(this);
    m_reply->setParent(this);
}
