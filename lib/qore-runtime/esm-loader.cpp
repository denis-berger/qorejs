#include "esm-loader.h"

#include "event-tracker.h"
#include "require.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSValue>
#include <QQmlEngine>
#include <QStringList>

// -----------------------------------------------------------------------------
// ModuleLoader

ModuleLoader::ModuleLoader(QQmlEngine& engine, QObject* parent)
    : QObject(parent)
    , m_engine(engine)
{
}

// -----------------------------------------------------------------------------

static bool tryWithExtensions(QString& path)
{
    if (QFile::exists(path))
        return true;

    for (const auto& ext : { ".mjs", ".js" }) {
        QString withExt = path + ext;
        if (QFile::exists(withExt)) { path = withExt; return true; }
    }

    return false;
}

// -----------------------------------------------------------------------------

QString ModuleLoader::resolve(const QString& request,
                              const QString& fromDir) const
{
    if (request.startsWith('/')) {
        QString candidate = request;
        if (tryWithExtensions(candidate))
            return QFileInfo(candidate).canonicalFilePath();
        return {};
    }

    if (request.startsWith("./") || request.startsWith("../")) {
        QString candidate = QDir(fromDir).filePath(request);
        if (tryWithExtensions(candidate))
            return QFileInfo(candidate).canonicalFilePath();
        return {};
    }

    // Bare name → the shared search dirs (QOREJS_PATH, prefix, /usr)
    for (const QString& dir : moduleSearchDirs()) {
        QString candidate = QDir(dir).filePath(request);
        if (tryWithExtensions(candidate))
            return QFileInfo(candidate).canonicalFilePath();
    }

    return {};
}

// -----------------------------------------------------------------------------

QJSValue ModuleLoader::load(const QString& path, const QString& fromDir)
{
    QString abs = resolve(path, fromDir);
    if (abs.isEmpty()) {
        m_engine.throwError(QJSValue::URIError,
            QStringLiteral("importModule: cannot resolve '%1' from '%2'")
                .arg(path, fromDir));
        return QJSValue::UndefinedValue;
    }

    auto cached = m_cache.constFind(abs);
    if (cached != m_cache.constEnd())
        return cached.value();

    // Quirk #39: V4 reuses the script-compiled unit for this URL and
    // segfaults in QV4::Module::evaluate. Importing FIRST is fine (the
    // module unit is cached above), so only this order is refused.
    if (m_require && m_require->compiledAsScript(abs)) {
        m_engine.throwError(QJSValue::TypeError,
            QStringLiteral("importModule: '%1' was already loaded with require(); "
                           "importing a CommonJS-compiled file as an ES module "
                           "crashes Qt's JS engine (V4 quirk #39) — load each file "
                           "with one loader").arg(abs));
        return QJSValue::UndefinedValue;
    }

    QJSValue ns = m_engine.importModule(abs);
    if (ns.isError()) {
        m_engine.throwError(ns);
        return QJSValue::UndefinedValue;
    }

    m_cache.insert(abs, ns);
    return ns;
}

// -----------------------------------------------------------------------------

void installEsmLoader(QQmlEngine& engine, ModuleLoader& loader,
                      const QString& rootDir)
{
    QJSValue loaderJs = engine.newQObject(&loader);
    QJSValue factory = engine.evaluate(QStringLiteral(R"JS(
        (function(h, dir){
            return function importModule(path){
                return h.load(path,
                    typeof __dirname !== 'undefined' ? __dirname : dir);
            };
        })
    )JS"));

    QJSValue fn = factory.call({ loaderJs, rootDir });

    engine.globalObject().setProperty(QStringLiteral("importModule"), fn);
    QQmlEngine::setObjectOwnership(&loader, QQmlEngine::CppOwnership);
}

// -----------------------------------------------------------------------------

int runEsmFile(QQmlEngine& engine, EventTracker& tracker,
               const QString& path)
{
    QString absPath = QFileInfo(path).absoluteFilePath();
    QJSValue ns = engine.importModule(absPath);

    if (ns.isError()) {
        // V4 returns the error object; extract message and stack.
        QString msg   = ns.property("message").toString();
        QString file  = ns.property("fileName").toString();
        int line      = ns.property("lineNumber").toInt();
        QString stack = ns.property("stack").toString();

        QString out;
        if (!msg.isEmpty()) {
            out = QStringLiteral("Uncaught %1").arg(msg);
            if (!file.isEmpty())
                out += QStringLiteral(" @%1:%2").arg(file).arg(line);
            if (!stack.isEmpty())
                out += QStringLiteral("\n") + stack;
        } else {
            // Non-Error rejection or empty error — print whatever V4 gave us.
            out = QStringLiteral("Uncaught ") + ns.toString();
        }

        fprintf(stderr, "%s\n", out.toUtf8().constData());
        fflush(stderr);
        return 1;
    }

    tracker.topLevelFinished();
    return -1;
}
