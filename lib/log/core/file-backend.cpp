#include <qorelog/file-backend.h>

#include <QDateTime>
#include <QFileInfo>
#include <QMutexLocker>

#include <utility>

namespace QoreLog {

FileBackend::FileBackend(const QString& path, QObject* parent)
    : LogBackend(parent), m_file(path)
{
    // Unbuffered: QFile keeps what it could not write, and with a full disk that is all
    // that comes. A device or a pipe has no end to append to.
    const QFileInfo info(path);
    QIODevice::OpenMode mode = QIODevice::WriteOnly | QIODevice::Unbuffered;
    if (!info.exists() || info.isFile())
        mode |= QIODevice::Append;
    if (!m_file.open(mode)) {
        qWarning("FileBackend: cannot open '%s' for writing — records will be dropped",
                 qPrintable(path));
        return;
    }
    write(QStringLiteral("# log opened ")
          + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
}

void FileBackend::emitRecord(const LogRecord& r)
{
    if (m_file.isOpen())
        write(logRecordToLine(r));
}

void FileBackend::write(const QString& line)
{
    const QByteArray bytes = line.toUtf8() + '\n';
    QMutexLocker lock(&m_writeMutex);
    const bool failed = m_file.write(bytes) != bytes.size();
    if (std::exchange(m_failed, failed) == failed || !failed)
        return;
    const QString why = m_file.errorString();
    lock.unlock();
    report(QStringLiteral("FileBackend: cannot write to '%1': %2. Records are lost.")
               .arg(m_file.fileName(), why));
}

} // namespace QoreLog
