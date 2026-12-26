#pragma once

#include <QObject>
#include <QUrl>

class JsUrl : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE JsUrl() : QObject(nullptr) {}
    Q_INVOKABLE explicit JsUrl(const QString& url) : QObject(nullptr), m_url(url) {}

    Q_INVOKABLE void setUrl(const QString& url) { m_url.setUrl(url); }
    Q_INVOKABLE void setUrl(const QString& url, int mode) { m_url.setUrl(url, QUrl::ParsingMode(mode)); }
    // The options are UrlFormattingOption values. toString() takes none: V4 calls its own
    // for any toString(), without arguments.
    Q_INVOKABLE QString url(int options = QUrl::PrettyDecoded) const
        { return m_url.url(formatting(options)); }
    Q_INVOKABLE QString toString() const        { return m_url.toString(); }
    Q_INVOKABLE QString toDisplayString(int options = QUrl::PrettyDecoded) const
        { return m_url.toDisplayString(formatting(options)); }

    Q_INVOKABLE QString scheme() const      { return m_url.scheme(); }
    Q_INVOKABLE void setScheme(const QString& s) { m_url.setScheme(s); }
    Q_INVOKABLE QString host() const        { return m_url.host(); }
    Q_INVOKABLE void setHost(const QString& h) { m_url.setHost(h); }
    Q_INVOKABLE int port() const            { return m_url.port(); }
    Q_INVOKABLE void setPort(int p)         { m_url.setPort(p); }
    Q_INVOKABLE QString path() const        { return m_url.path(); }
    Q_INVOKABLE void setPath(const QString& p) { m_url.setPath(p); }
    Q_INVOKABLE QString query() const       { return m_url.query(); }
    Q_INVOKABLE void setQuery(const QString& q) { m_url.setQuery(q); }
    Q_INVOKABLE QString fragment() const    { return m_url.fragment(); }
    Q_INVOKABLE void setFragment(const QString& f) { m_url.setFragment(f); }
    Q_INVOKABLE QString userName() const    { return m_url.userName(); }
    Q_INVOKABLE void setUserName(const QString& u) { m_url.setUserName(u); }
    Q_INVOKABLE QString password() const    { return m_url.password(); }
    Q_INVOKABLE void setPassword(const QString& p) { m_url.setPassword(p); }

    Q_INVOKABLE QString fileName() const    { return m_url.fileName(); }
    Q_INVOKABLE QString authority() const   { return m_url.authority(); }

    Q_INVOKABLE bool isValid() const        { return m_url.isValid(); }
    Q_INVOKABLE bool isEmpty() const        { return m_url.isEmpty(); }
    Q_INVOKABLE bool isLocalFile() const    { return m_url.isLocalFile(); }
    Q_INVOKABLE bool isRelative() const     { return m_url.isRelative(); }

    Q_INVOKABLE QString toLocalFile() const { return m_url.toLocalFile(); }
    Q_INVOKABLE QString errorString() const { return m_url.errorString(); }

    enum ParsingMode {
        TolerantMode = QUrl::TolerantMode,
        StrictMode   = QUrl::StrictMode,
        DecodedMode  = QUrl::DecodedMode,
    };
    Q_ENUM(ParsingMode)

    enum UrlFormattingOption {
        None            = QUrl::None,
        RemoveScheme    = QUrl::RemoveScheme,
        RemovePassword  = QUrl::RemovePassword,
        RemoveUserInfo  = QUrl::RemoveUserInfo,
        RemovePort      = QUrl::RemovePort,
        RemoveAuthority = QUrl::RemoveAuthority,
        RemovePath      = QUrl::RemovePath,
        RemoveQuery     = QUrl::RemoveQuery,
        RemoveFragment  = QUrl::RemoveFragment,
        PreferLocalFile = QUrl::PreferLocalFile,
        StripTrailingSlash = QUrl::StripTrailingSlash,
    };
    Q_ENUM(UrlFormattingOption)

private:
    static QUrl::FormattingOptions formatting(int options)
        { return QUrl::FormattingOptions(QUrl::UrlFormattingOption(options)); }

    QUrl m_url;
};
