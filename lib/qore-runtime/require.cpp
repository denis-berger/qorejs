#include "require.h"
#include "runner.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSValue>
#include <QQmlEngine>
#include <QStringList>

// -----------------------------------------------------------------------------

QStringList moduleSearchDirs()
{
    QStringList dirs;
    const QByteArray env = qgetenv("QOREJS_PATH");
    for (const auto& dir : QString::fromLocal8Bit(env).split(':', Qt::SkipEmptyParts))
        dirs.append(dir);
#ifdef QOREJS_JS_RELDIR
    // Installed layout: <prefix>/bin/qorejs + <prefix>/lib/qorejs/js.
    if (QCoreApplication::instance()) {
        const QString rel = QDir::cleanPath(QCoreApplication::applicationDirPath()
                                            + QStringLiteral("/../")
                                            + QStringLiteral(QOREJS_JS_RELDIR));
        if (!dirs.contains(rel))
            dirs.append(rel);
    }
#endif
    const QString sys = QStringLiteral("/usr/lib/qorejs/js");
    if (!dirs.contains(sys))
        dirs.append(sys);
    return dirs;
}

// -----------------------------------------------------------------------------

RequireHost::RequireHost(QQmlEngine& engine, QObject* parent)
    : QObject(parent)
    , m_engine(engine)
    , m_call(engine)
    , m_native(engine)
{
}

// -----------------------------------------------------------------------------

void RequireHost::setRootDir(const QString& dir)
{
    m_rootDir = dir;
}

// -----------------------------------------------------------------------------

void RequireHost::setTracker(EventTracker* tracker)
{
    m_tracker = tracker;
    m_native.setTracker(tracker);
}

// -----------------------------------------------------------------------------

void RequireHost::setMainScript(const QString& path)
{
    const QString real = QFileInfo(path).canonicalFilePath();
    if (!real.isEmpty())
        m_scripts.insert(real);
}

// -----------------------------------------------------------------------------

bool findModuleFile(QString& path, std::initializer_list<const char*> extensions)
{
    // Not isFile(): a pipe or a device can be loaded. A directory cannot, and
    // must not hide the file of the same name.
    const auto loadable = [](const QString& p) {
        const QFileInfo fi(p);
        return fi.exists() && !fi.isDir();
    };
    if (loadable(path))
        return true;

    for (const char* ext : extensions) {
        const QString withExt = path + QLatin1String(ext);
        if (loadable(withExt)) {
            path = withExt;
            return true;
        }
    }
    return false;
}

// -----------------------------------------------------------------------------

QString RequireHost::resolve(const QString& request, const QString& fromDir) const
{
    QString base = fromDir.isEmpty() ? m_rootDir : fromDir;

    // Qt resource paths bypass filesystem resolution: an embedded host
    // (--serve-state / --remote-state, app/qorejs/remote-mode.cpp) requires
    // modules the binary carries. loadFile() already goes through QFile, which
    // reads resources, and QFileInfo(":/a/b.js").absolutePath() is ":/a" — so a
    // qrc module's __dirname stays inside the resource tree and a nested
    // __dirname-relative lookup (lib/device-proxy.js copying its relay) works
    // unchanged. Normalizing "qrc:/" to ":/" keeps ONE cache key per module.
    // NOT dead code: the bare ":/foo" form already resolved here by accident
    // (it misses the ./ ../ / branch and QDir::filePath passes ":/" through),
    // but "qrc:/foo" did not, and canonicalFilePath() is a no-op on resources.
    if (request.startsWith(QLatin1String("qrc:/")) ||
        request.startsWith(QLatin1String(":/"))) {
        QString candidate = request.startsWith(QLatin1Char(':'))
                                ? request
                                : QStringLiteral(":") + request.mid(4);
        if (findModuleFile(candidate, { ".js", ".json" }))
            return candidate;
        return {};
    }

    auto tryDir = [&](const QString& dir) -> QString {
        QString candidate = QDir(dir).filePath(request);
        if (findModuleFile(candidate, { ".js", ".json" })) {
            return QFileInfo(candidate).canonicalFilePath();
        }
        return {};
    };

    if (request.startsWith("./") || request.startsWith("../") ||
        request.startsWith('/')) {
        QString r = tryDir(base);
        if (!r.isEmpty())
            return r;
        return {};
    }

    for (const QString& dir : moduleSearchDirs()) {
        QString r = tryDir(dir);
        if (!r.isEmpty())
            return r;
    }
    return {};
}

// -----------------------------------------------------------------------------

QJSValue RequireHost::loadFile(const QString& absPath)
{
    auto cached = m_cache.constFind(absPath);
    if (cached != m_cache.constEnd())
        return cached.value();

    QFile f(absPath);
    if (!f.open(QIODevice::ReadOnly)) {
        m_engine.throwError(QJSValue::URIError,
            QStringLiteral("require: cannot open %1").arg(absPath));
        return QJSValue::UndefinedValue;
    }
    QByteArray src = f.readAll();
    f.close();

    // An executable tool with `#!/usr/bin/env qorejs` must stay require-able,
    // e.g. so a test can drive its exported pieces in-process.
    maskShebang(src);

    QFileInfo fi(absPath);
    if (fi.suffix().compare("json", Qt::CaseInsensitive) == 0) {
        QJSValue parser = m_engine.globalObject()
                              .property("JSON").property("parse");
        QJSValue exports = parser.call({ QString::fromUtf8(src) });
        if (exports.isError()) {
            // Don't cache; surface the SyntaxError to the caller.
            // (Returning an error QJSValue from a Q_INVOKABLE does NOT
            // re-throw in V4 — it just lands as a plain Error object.)
            m_engine.throwError(exports);
            return QJSValue::UndefinedValue;
        }
        m_cache.insert(absPath, exports);
        return exports;
    }

    // CommonJS wrapper. require and importModule are closures that know the
    // module's directory. No newline before the source: its line numbers stay.
    QString dirName = fi.absolutePath();
    QString wrapped = QStringLiteral(
        "(function(exports, module, __filename, __dirname, require, importModule){"
    ) + QString::fromUtf8(src) + QStringLiteral("\n});");

    QJSValue factory = m_engine.evaluate(wrapped, absPath);
    if (factory.isError()) {
        m_engine.throwError(factory);
        return QJSValue::UndefinedValue;
    }
    // Compiled as a script now — from here an importModule() of this URL
    // would crash (quirk #39); a syntax error above leaves nothing behind.
    m_scripts.insert(absPath);

    QJSValue module  = m_engine.newObject();
    QJSValue exports = m_engine.newObject();
    module.setProperty("exports", exports);

    QJSValue requireFn = m_engine.evaluate(QStringLiteral(R"JS(
        (function(host, dir){ return function(req){ return host.require(req, dir); }; })
    )JS")).call({ m_engine.newQObject(this), dirName });
    QJSValue importFn;
    if (m_moduleLoader) {
        importFn = m_engine.evaluate(QStringLiteral(R"JS(
            (function(loader, dir){ return function(path){ return loader.load(path, dir); }; })
        )JS")).call({ m_engine.newQObject(m_moduleLoader), dirName });
    }

    m_cache.insert(absPath, exports); // tentative, for cycles

    const JsOutcome result = m_call(factory, { exports, module, absPath, dirName,
                                               requireFn, importFn });
    if (result.threw) {
        m_cache.remove(absPath);
        m_engine.throwError(result.value);
        return QJSValue::UndefinedValue;
    }

    QJSValue finalExports = module.property("exports");
    m_cache.insert(absPath, finalExports);
    return finalExports;
}

// -----------------------------------------------------------------------------

QJSValue RequireHost::require(const QString& request, const QString& fromDir)
{
    // `qore:<name>` resolves to a first-party binding plugin, not a file.
    if (NativeBindings::isNativeScheme(request))
        return m_native.load(request);

    QString abs = resolve(request, fromDir);
    if (abs.isEmpty()) {
        m_engine.throwError(QJSValue::URIError,
            QStringLiteral("require: cannot resolve '%1' from '%2'")
                .arg(request, fromDir.isEmpty() ? m_rootDir : fromDir));
        return QJSValue::UndefinedValue;
    }
    return loadFile(abs);
}

// -----------------------------------------------------------------------------

void installRequire(QQmlEngine& engine, RequireHost& host, const QString& rootDir)
{
    host.setRootDir(rootDir);
    QJSValue hostJs = engine.newQObject(&host);
    // Top-level require names no directory: resolve() takes the root one.
    QJSValue factory = engine.evaluate(QStringLiteral(R"JS(
        (function(h){
            return function require(req){ return h.require(req, ""); };
        })
    )JS"));
    QJSValue fn = factory.call({ hostJs });
    engine.globalObject().setProperty(QStringLiteral("require"), fn);
    // host is owned by caller; mark it as cpp-owned so QJSEngine doesn't
    // try to GC it.
    QQmlEngine::setObjectOwnership(&host, QQmlEngine::CppOwnership);
}
