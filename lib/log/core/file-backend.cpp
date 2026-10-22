#include <qorelog/file-backend.h>

#include <QDateTime>
#include <QFileInfo>
#include <QMutexLocker>
#include <QUrl>
#include <QtGlobal>

namespace QoreLog {

FileBackend::FileBackend(const QString& path, QObject* parent)
    : LogBackend(parent), m_file(path)
{
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        qWarning("FileBackend: cannot open '%s' for writing — records will be dropped",
                 qPrintable(path));
    else
        m_file.write(QStringLiteral("# log opened\n").toUtf8());
}

static QString levelToken(QtMsgType t)
{
    switch (t) {
    case QtDebugMsg:    return QStringLiteral("DBG");
    case QtInfoMsg:     return QStringLiteral("INF");
    case QtWarningMsg:  return QStringLiteral("WRN");
    case QtCriticalMsg: return QStringLiteral("ERR");
    default:            return QStringLiteral("ERR");
    }
}

void FileBackend::emitRecord(const LogRecord& r)
{
    if (!m_file.isOpen())
        return;

    const QString t = QDateTime::fromMSecsSinceEpoch(r.timestampMs)
                          .time().toString(QStringLiteral("HH:mm:ss.zzz"));

    QString line = QStringLiteral("[%1] [%2] [%3] %4")
                       .arg(t, levelToken(r.type), r.category, r.msg);

    if (r.line > 0 && !r.file.isEmpty()) {
        QString f = r.file;
        if (f.startsWith(u"file:"))
            f = QUrl(f).path();
        line += QStringLiteral("  @ %1:%2").arg(QFileInfo(f).fileName()).arg(r.line);
    }
    line += u'\n';

    QMutexLocker lock(&m_writeMutex);
    m_file.write(line.toUtf8());
    m_file.flush();
}

} // namespace QoreLog
