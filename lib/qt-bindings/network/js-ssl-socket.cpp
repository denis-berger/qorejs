#include "js-ssl-socket.h"
#include "event-tracker.h"
#include "js-args.h"

#include <QFile>
#include <QSslCertificate>
#include <QSslKey>

// -----------------------------------------------------------------------------

thread_local EventTracker* JsSslSocket::s_tracker = nullptr;

// -----------------------------------------------------------------------------

JsSslSocket::JsSslSocket()
    : QSslSocket()
{
    connect(this, &QAbstractSocket::stateChanged,
            this, &JsSslSocket::onStateChanged);
}

JsSslSocket::~JsSslSocket()
{
    // A connected socket still changes state in the base destructor.
    disconnect(this, &QAbstractSocket::stateChanged, this, &JsSslSocket::onStateChanged);
    if (m_retained)
        releaseTracker();
}

// --- connection -------------------------------------------------------------

void JsSslSocket::connectToHostEncrypted(const QString& host, int port)
{
    if (const auto p = portArg(this, port)) {
        retainTracker();
        QSslSocket::connectToHostEncrypted(host, *p);
    }
}

void JsSslSocket::connectToHost(const QString& host, int port)
{
    if (const auto p = portArg(this, port)) {
        retainTracker();
        QSslSocket::connectToHost(host, *p);
    }
}

void JsSslSocket::connectToHost(const QString& host, int port, int openMode)
{
    if (const auto p = portArg(this, port)) {
        retainTracker();
        QSslSocket::connectToHost(host, *p, QIODevice::OpenMode(openMode));
    }
}

void JsSslSocket::disconnectFromHost()
{
    QSslSocket::disconnectFromHost();
}

bool JsSslSocket::waitForConnected(int msecs)       { return QSslSocket::waitForConnected(msecs); }
bool JsSslSocket::waitForEncrypted(int msecs)       { return QSslSocket::waitForEncrypted(msecs); }
bool JsSslSocket::waitForReadyRead(int msecs)       { return QSslSocket::waitForReadyRead(msecs); }
bool JsSslSocket::waitForDisconnected(int msecs)    { return QSslSocket::waitForDisconnected(msecs); }
bool JsSslSocket::waitForBytesWritten(int msecs)    { return QSslSocket::waitForBytesWritten(msecs); }

// --- SSL state / config ------------------------------------------------------

QVariantMap JsSslSocket::peerCertificate() const
{
    QVariantMap m;
    const QSslCertificate c = QSslSocket::peerCertificate();
    if (c.isNull())
        return m;
    // subjectInfo/issuerInfo return QStringList; .value(0) is "" if absent.
    m.insert(QStringLiteral("serialNumber"),  c.serialNumber());
    m.insert(QStringLiteral("subjectCN"),     c.subjectInfo(QSslCertificate::CommonName).value(0));
    m.insert(QStringLiteral("issuerCN"),      c.issuerInfo(QSslCertificate::CommonName).value(0));
    m.insert(QStringLiteral("subjectOrg"),    c.subjectInfo(QSslCertificate::Organization).value(0));
    m.insert(QStringLiteral("issuerOrg"),     c.issuerInfo(QSslCertificate::Organization).value(0));
    m.insert(QStringLiteral("effectiveDate"), c.effectiveDate().toString(Qt::ISODate));
    m.insert(QStringLiteral("expiryDate"),    c.expiryDate().toString(Qt::ISODate));
    m.insert(QStringLiteral("isSelfSigned"),  c.isSelfSigned());
    return m;
}

QVariantList JsSslSocket::sslErrorsList() const
{
    QVariantList out;
    for (const QSslError& e : QSslSocket::sslHandshakeErrors()) {
        QVariantMap m;
        m.insert(QStringLiteral("error"), static_cast<int>(e.error()));
        m.insert(QStringLiteral("errorString"), e.errorString());
        out.append(m);
    }
    return out;
}

bool JsSslSocket::setLocalCertificateFromFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QList<QSslCertificate> chain = QSslCertificate::fromDevice(&f, QSsl::Pem);
    if (chain.isEmpty())
        return false;
    QSslSocket::setLocalCertificateChain(chain);
    return true;
}

bool JsSslSocket::setPrivateKeyFromFile(const QString& path, const QString& algorithm)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QSsl::KeyAlgorithm algo = (algorithm.compare(QStringLiteral("ec"), Qt::CaseInsensitive) == 0)
        ? QSsl::Ec : QSsl::Rsa;
    const QSslKey key(&f, algo, QSsl::Pem);
    if (key.isNull())
        return false;
    QSslSocket::setPrivateKey(key);
    return true;
}

// --- tracker lifecycle (mirrors JsTcpSocket) --------------------------------

void JsSslSocket::onStateChanged(QAbstractSocket::SocketState state)
{
    if (state == QAbstractSocket::UnconnectedState)
        releaseTracker();
}

void JsSslSocket::retainTracker()
{
    if (!m_retained && s_tracker) {
        s_tracker->retain();
        m_retained = true;
    }
    m_gcPin.pin(this);
}

void JsSslSocket::releaseTracker()
{
    if (m_retained && s_tracker) {
        s_tracker->release();
        m_retained = false;
    }
    m_gcPin.unpin(this);
}
