#pragma once

#include <QJSValue>
#include <QString>

class HttpAnswer;
class QHttpServerRequest;

// One serveStatic() mount: the files under a directory, at a URL prefix.
class StaticMount {
public:
    StaticMount(const QString& rootDir, const QString& urlPrefix, const QJSValue& fallback);

    // `path` is the prefix or lies below it ("/s" has "/s/a", not "/sa").
    bool covers(const QString& path) const;

    // Answers `request` if this mount has a file for it. One outside the root,
    // through ".." or a link, counts as missing.
    bool serve(const QString& path, const QHttpServerRequest& request, HttpAnswer& answer) const;

    // The single-page-app fallback: a file under the root, or a function.
    bool hasFallback() const { return !m_fallback.isEmpty() || m_fallbackFn.isCallable(); }
    const QJSValue& fallbackFunction() const { return m_fallbackFn; }
    bool serveFallbackFile(HttpAnswer& answer) const;

private:
    QString  m_prefix;      // without a trailing slash, so "" for the whole site
    QString  m_root;
    QString  m_fallback;
    QJSValue m_fallbackFn;
};
