#include "static-files.h"
#include "http-answer.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHttpServerRequest>
#include <QMimeDatabase>

using SC = QHttpServerResponse::StatusCode;
using WellKnown = QHttpHeaders::WellKnownHeader;

// -----------------------------------------------------------------------------

StaticMount::StaticMount(const QString& rootDir, const QString& urlPrefix,
                         const QJSValue& fallback)
    : m_prefix(urlPrefix), m_root(QFileInfo(rootDir).absoluteFilePath())
{
    while (m_prefix.endsWith(u'/'))
        m_prefix.chop(1);
    if (!m_prefix.isEmpty() && !m_prefix.startsWith(u'/'))
        m_prefix.prepend(u'/');
    if (fallback.isCallable())
        m_fallbackFn = fallback;
    else if (!fallback.isUndefined() && !fallback.isNull())
        m_fallback = fallback.toString();
}

bool StaticMount::covers(const QString& path) const
{
    return path.startsWith(m_prefix)
        && (path.size() == m_prefix.size() || path.at(m_prefix.size()) == u'/');
}

// -----------------------------------------------------------------------------

// "gzip;q=0" refuses it, and so does "*;q=0" without gzip.
static bool acceptsGzip(const QByteArray& header)
{
    bool star = false;
    for (const QByteArray& part : header.split(',')) {
        const QList<QByteArray> kv = part.split(';');
        const QByteArray coding = kv.first().trimmed().toLower();
        bool zero = false;
        for (qsizetype i = 1; i < kv.size(); ++i) {
            const QByteArray p = kv[i].trimmed().toLower();
            if (p.startsWith("q=") && p.mid(2).toDouble() <= 0.0)
                zero = true;
        }
        if (coding == "gzip")
            return !zero;
        if (coding == "*")
            star = !zero;
    }
    return star;
}

// The canonical target must live under the canonical root. Asked per request: the
// root may be a link that is switched to a new version of the site.
static bool isUnder(const QString& root, const QString& canonicalFile)
{
    QString base = QFileInfo(root).canonicalFilePath();
    if (base.isEmpty() || canonicalFile.isEmpty())
        return false;
    if (!base.endsWith(u'/'))
        base += u'/';
    return canonicalFile.startsWith(base);
}

// -----------------------------------------------------------------------------

bool StaticMount::serve(const QString& path, const QHttpServerRequest& request,
                        HttpAnswer& answer) const
{
    QString rel = path.mid(m_prefix.size());
    while (rel.startsWith(u'/'))
        rel.remove(0, 1);
    const QString full = QDir(m_root).filePath(rel);
    QFileInfo file(full);
    if (file.isDir())
        file.setFile(QDir(full).filePath(QStringLiteral("index.html")));

    // <file>.gz instead of the file, also when there is no plain one. A .gz older than its plain
    // file was left behind when that was replaced.
    const QFileInfo gz(file.filePath() + QStringLiteral(".gz"));
    const bool gzFresh = gz.isFile()
        && (!file.isFile() || gz.lastModified() >= file.lastModified());
    const bool useGz = gzFresh && acceptsGzip(request.value("Accept-Encoding"));
    if (!useGz && !file.isFile())
        return false;
    const QFileInfo& sent = useGz ? gz : file;

    const QString canonical = sent.canonicalFilePath();
    if (!isUnder(m_root, canonical))
        return false;

    const auto method = request.method();
    if (method != QHttpServerRequest::Method::Get && method != QHttpServerRequest::Method::Head) {
        QHttpServerResponse refused(SC::MethodNotAllowed);
        QHttpHeaders h = refused.headers();
        h.append(WellKnown::Allow, "GET, HEAD");
        refused.setHeaders(std::move(h));
        answer.send(refused);
        return true;
    }

    // An edit changes the ETag. The .gz has its own: another body.
    const QDateTime mtime = sent.lastModified().toUTC();
    const QByteArray etag = QStringLiteral("\"%1-%2%3\"")
                                .arg(mtime.toSecsSinceEpoch())
                                .arg(sent.size())
                                .arg(useGz ? QStringLiteral("-gz") : QString()).toLatin1();
    QHttpHeaders h;
    h.append(WellKnown::ETag, etag);
    // Always ask: a 304 is cheap, and a max-age would serve what is no longer there.
    h.append(WellKnown::CacheControl, "no-cache");
    if (gzFresh)
        h.append(WellKnown::Vary, "Accept-Encoding");

    if (request.value("If-None-Match").contains(etag)) {
        QHttpServerResponse notModified(QByteArray(), SC::NotModified);
        notModified.setHeaders(std::move(h));
        answer.send(notModified);
        return true;
    }

    // By the name of the plain file. instantiateStreaming() refuses anything but application/wasm.
    const QMimeDatabase db;
    const QMimeType type = useGz
        ? db.mimeTypeForFile(file.fileName(), QMimeDatabase::MatchExtension)
        : db.mimeTypeForFile(canonical);
    h.append(WellKnown::ContentType, type.name().toLatin1());
    if (useGz)
        h.append(WellKnown::ContentEncoding, "gzip");
    h.append(WellKnown::LastModified,
             (mtime.toString(QStringLiteral("ddd, dd MMM yyyy HH:mm:ss"))
              + QStringLiteral(" GMT")).toLatin1());
    answer.sendFile(canonical, h);
    return true;
}

// -----------------------------------------------------------------------------

bool StaticMount::serveFallbackFile(HttpAnswer& answer) const
{
    const QString file = QDir(m_root).filePath(m_fallback);
    if (m_fallback.isEmpty() || !QFileInfo(file).isFile())
        return false;
    QHttpHeaders h;
    h.append(WellKnown::ContentType, QMimeDatabase().mimeTypeForFile(file).name().toLatin1());
    answer.sendFile(file, h);
    return true;
}
