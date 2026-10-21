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
    // Append so restarts extend the log rather than clobber it. Text mode
    // translates '\n' to the platform line ending.
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        qWarning("FileBackend: cannot open '%s' for writing — records will be dropped",
                 qPrintable(path));
    else
        m_file.write(QStringLiteral("# qorejs log opened\n").toUtf8());
}

// Uppercase level token for file output (Zephyr-style, plan §4 — what you READ
// is uppercase even though the Logger METHODS are camelCase). Mirrors
// log-core.cpp's levelLabel() but uppercased; kept file-local so the two
// backends stay independently readable.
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

    // Source location, when present (QML console.* and C++ qC*; JS-mode logger
    // records carry none). Strip to a basename for readability.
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
