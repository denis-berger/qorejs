#pragma once

#include <QNetworkReply>
#include <QObject>

// Enum-only wrapper for QNetworkReply — registered as a JS global for
// error constant access (QNetworkReply.NoError, .HostNotFoundError, etc.).
// Not instantiable; actual QNetworkReply* instances come from
// QNetworkAccessManager and V4 handles them natively (slots, properties,
// signals are all accessible).
class JsNetworkReply : public QObject {
    Q_OBJECT

public:
    enum NetworkError {
        NoError                      = QNetworkReply::NoError,
        ConnectionRefusedError       = QNetworkReply::ConnectionRefusedError,
        RemoteHostClosedError        = QNetworkReply::RemoteHostClosedError,
        HostNotFoundError            = QNetworkReply::HostNotFoundError,
        TimeoutError                 = QNetworkReply::TimeoutError,
        OperationCanceledError       = QNetworkReply::OperationCanceledError,
        SslHandshakeFailedError      = QNetworkReply::SslHandshakeFailedError,
        TemporaryNetworkFailureError = QNetworkReply::TemporaryNetworkFailureError,
        NetworkSessionFailedError    = QNetworkReply::NetworkSessionFailedError,
        BackgroundRequestNotAllowedError = QNetworkReply::BackgroundRequestNotAllowedError,
        TooManyRedirectsError        = QNetworkReply::TooManyRedirectsError,
        InsecureRedirectError        = QNetworkReply::InsecureRedirectError,
        UnknownNetworkError          = QNetworkReply::UnknownNetworkError,
        ProxyConnectionRefusedError  = QNetworkReply::ProxyConnectionRefusedError,
        ProxyConnectionClosedError   = QNetworkReply::ProxyConnectionClosedError,
        ProxyNotFoundError           = QNetworkReply::ProxyNotFoundError,
        ProxyTimeoutError            = QNetworkReply::ProxyTimeoutError,
        ProxyAuthenticationRequiredError = QNetworkReply::ProxyAuthenticationRequiredError,
        UnknownProxyError            = QNetworkReply::UnknownProxyError,
        ContentAccessDenied          = QNetworkReply::ContentAccessDenied,
        ContentOperationNotPermittedError = QNetworkReply::ContentOperationNotPermittedError,
        ContentNotFoundError         = QNetworkReply::ContentNotFoundError,
        AuthenticationRequiredError  = QNetworkReply::AuthenticationRequiredError,
        ContentReSendError           = QNetworkReply::ContentReSendError,
        ContentConflictError         = QNetworkReply::ContentConflictError,
        ContentGoneError             = QNetworkReply::ContentGoneError,
        UnknownContentError          = QNetworkReply::UnknownContentError,
        ProtocolUnknownError         = QNetworkReply::ProtocolUnknownError,
        ProtocolInvalidOperationError = QNetworkReply::ProtocolInvalidOperationError,
        ProtocolFailure              = QNetworkReply::ProtocolFailure,
        InternalServerError          = QNetworkReply::InternalServerError,
        OperationNotImplementedError = QNetworkReply::OperationNotImplementedError,
        ServiceUnavailableError      = QNetworkReply::ServiceUnavailableError,
        UnknownServerError           = QNetworkReply::UnknownServerError,
    };
    Q_ENUM(NetworkError)
};
