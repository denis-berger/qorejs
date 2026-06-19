#include "js-network-reply-wrapper.h"

// -----------------------------------------------------------------------------

JsNetworkReplyWrapper::JsNetworkReplyWrapper(QNetworkReply* reply, QObject* parent)
    : QObject(parent)
    , m_reply(reply)
{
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
