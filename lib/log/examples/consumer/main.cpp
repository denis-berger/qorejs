// Minimal Core-only use: qC* into a FileBackend with a category filter.
//   qorelog-consumer <logfile>
#include <qorelog/file-backend.h>
#include <qorelog/log-core.h>

#include <QCoreApplication>
#include <QFile>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcNet, "net")

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 2)
        return 2;
    const QString path = QString::fromLocal8Bit(argv[1]);

    QoreLog::LogCore::installOnce();
    auto* core = QoreLog::LogCore::instance();
    auto* fb = core->fileBackend(path);
    fb->setFilter(QStringLiteral("net"), QtWarningMsg);
    core->addBackend(fb);

    qCInfo(lcNet) << "link up";             // filtered out
    qCWarning(lcNet) << "link flapping";
    qCInfo(core->category(QStringLiteral("db"))) << "runtime category";

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return 1;
    const QByteArray text = f.readAll();
    const bool ok = text.contains("link flapping") && !text.contains("link up")
                    && text.contains("runtime category");
    return ok ? 0 : 1;
}
