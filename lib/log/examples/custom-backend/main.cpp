// A custom sink: subclass LogBackend. This one buffers records in memory.
// emitRecord runs on the emitting thread (here also a worker), hence the
// mutex. Filtering is done by LogCore before emitRecord.
#include <qorelog/log-backend.h>
#include <qorelog/log-core.h>

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QMutex>
#include <QMutexLocker>
#include <QStringList>
#include <QThread>

#include <cstdio>

Q_LOGGING_CATEGORY(lcNet, "net")
Q_LOGGING_CATEGORY(lcDb, "db")

class MemoryBackend : public QoreLog::LogBackend {
public:
    using LogBackend::LogBackend;

    void emitRecord(const QoreLog::LogRecord& r) override
    {
        const QString line = QStringLiteral("[%1] %2: %3")
                                 .arg(QoreLog::logLevelLabel(r.type), r.category, r.msg);
        QMutexLocker lock(&m_mutex);
        m_lines.append(line);
    }

    QStringList lines() const
    {
        QMutexLocker lock(&m_mutex);
        return m_lines;
    }

private:
    mutable QMutex m_mutex;
    QStringList m_lines;
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    QoreLog::LogCore::installOnce();
    auto* core = QoreLog::LogCore::instance();

    auto* mem = new MemoryBackend;
    mem->setDefaultLevel(QtWarningMsg);
    mem->setFilter("db", QtInfoMsg);
    core->addBackend(mem);                // takes ownership

    qCDebug(lcNet) << "dial";             // dropped
    qCInfo(lcNet) << "link up";           // dropped
    qCInfo(lcDb) << "pool ready";
    qCWarning(lcNet) << "link flapping";

    QThread* worker = QThread::create([] { qCCritical(lcDb) << "replica lost"; });
    worker->start();
    worker->wait();
    delete worker;

    const QStringList got = mem->lines();
    for (const QString& l : got)
        std::printf("%s\n", qPrintable(l));

    const QStringList want = {
        QStringLiteral("[inf] db: pool ready"),
        QStringLiteral("[wrn] net: link flapping"),
        QStringLiteral("[err] db: replica lost"),
    };
    return got == want ? 0 : 1;
}
