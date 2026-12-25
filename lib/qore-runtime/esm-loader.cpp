#include "esm-loader.h"

#include "event-tracker.h"
#include "js-call.h"
#include "require.h"
#include "runner.h"

#include <QDir>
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

void ModuleLoader::setRequireHost(RequireHost* host)
{
    m_require = host;
    host->setModuleLoader(this);
}

// -----------------------------------------------------------------------------

QString ModuleLoader::resolve(const QString& request,
                              const QString& fromDir) const
{
    if (request.startsWith('/')) {
        QString candidate = request;
        if (findModuleFile(candidate, { ".mjs", ".js" }))
            return QFileInfo(candidate).canonicalFilePath();
        return {};
    }

    if (request.startsWith("./") || request.startsWith("../")) {
        QString candidate = QDir(fromDir).filePath(request);
        if (findModuleFile(candidate, { ".mjs", ".js" }))
            return QFileInfo(candidate).canonicalFilePath();
        return {};
    }

    // Bare name → the shared search dirs (QOREJS_PATH, prefix, /usr)
    for (const QString& dir : moduleSearchDirs()) {
        QString candidate = QDir(dir).filePath(request);
        if (findModuleFile(candidate, { ".mjs", ".js" }))
            return QFileInfo(candidate).canonicalFilePath();
    }

    return {};
}

// -----------------------------------------------------------------------------

QJSValue ModuleLoader::load(const QString& path, const QString& callerDir)
{
    const QString fromDir = callerDir.isEmpty() && m_require ? m_require->rootDir()
                                                             : callerDir;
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
            QStringLiteral("importModule: '%1' already runs as a script (loaded "
                           "with require(), or the main script); importing it "
                           "as an ES module too crashes Qt's JS engine (V4 quirk "
                           "#39) — load each file with one loader").arg(abs));
        return QJSValue::UndefinedValue;
    }

    // V4 runs a module once and then hands out its namespace, finished or not:
    // one that threw has to throw again here.
    const auto failed = m_failed.constFind(abs);
    if (failed != m_failed.constEnd()) {
        m_engine.throwError(failed.value());
        return QJSValue::UndefinedValue;
    }

    const JsOutcome ns = importJs(m_engine, abs);
    if (ns.threw) {
        m_failed.insert(abs, ns.value);
        m_engine.throwError(ns.value);
        return QJSValue::UndefinedValue;
    }

    m_cache.insert(abs, ns.value);
    return ns.value;
}

// -----------------------------------------------------------------------------

void installEsmLoader(QQmlEngine& engine, ModuleLoader& loader)
{
    QJSValue loaderJs = engine.newQObject(&loader);
    QJSValue factory = engine.evaluate(QStringLiteral(R"JS(
        (function(h){
            return function importModule(path){ return h.load(path, ""); };
        })
    )JS"));

    QJSValue fn = factory.call({ loaderJs });

    engine.globalObject().setProperty(QStringLiteral("importModule"), fn);
    QQmlEngine::setObjectOwnership(&loader, QQmlEngine::CppOwnership);
}

// -----------------------------------------------------------------------------

int runEsmFile(QQmlEngine& engine, EventTracker& tracker,
               const QString& path)
{
    const JsOutcome outcome = importJs(engine, QFileInfo(path).absoluteFilePath());
    tracker.topLevelFinished();
    return exitCodeOf(outcome);
}
