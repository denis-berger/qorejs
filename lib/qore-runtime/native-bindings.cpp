#include "native-bindings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLibrary>
#include <QProcessEnvironment>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QTextStream>

using RegisterFn = NativeBindings::RegisterFn;

namespace {

// The static-module table (see NativeBindings::registerBuiltin). Function-local
// static: no static-init-order hazard across TUs.
QHash<QString, RegisterFn>& builtinTable()
{
    static QHash<QString, RegisterFn> table;
    return table;
}

} // namespace

void NativeBindings::registerBuiltin(const QString& name, RegisterFn fn)
{
    builtinTable().insert(name, fn);
}

void addHostImportPaths(QQmlEngine& engine)
{
    // Build-tree layout: <build>/qorejs finds <build>/qml.
    engine.addImportPath(QCoreApplication::applicationDirPath() +
                         QStringLiteral("/qml"));

    // Installed layout: <prefix>/bin/qorejs + <prefix>/<libdir>/qt6/qml. Discover
    // the latter relative to the exe so a self-contained `cmake --install
    // --prefix` runs without QML_IMPORT_PATH. QOREJS_QML_RELDIR is the
    // configure-time CMAKE_INSTALL_LIBDIR + "/qt6/qml" (e.g. "lib/qt6/qml" or
    // "lib/x86_64-linux-gnu/qt6/qml"). Under /usr this resolves to Qt's own qml
    // dir (already on the import path) — a no-op there.
#ifdef QOREJS_QML_RELDIR
    engine.addImportPath(QCoreApplication::applicationDirPath() +
                         QStringLiteral("/../") + QStringLiteral(QOREJS_QML_RELDIR));
#endif

    const QString qmlPath =
        QProcessEnvironment::systemEnvironment().value(QStringLiteral("QML_IMPORT_PATH"));
    if (!qmlPath.isEmpty()) {
        // Backwards: each path added goes in front of the ones before it.
        const auto paths = qmlPath.split(QLatin1Char(':'), Qt::SkipEmptyParts);
        for (auto it = paths.crbegin(); it != paths.crend(); ++it)
            engine.addImportPath(*it);
    }
}

namespace {

// Parse the `plugin <name>` line out of a qmldir so we don't hard-code the
// library file name (qt_add_qml_module derives it from PLUGIN_TARGET).
QString pluginNameFromQmldir(const QString& qmldirPath)
{
    QFile f(qmldirPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    QTextStream in(&f);
    static const QRegularExpression re(
        QStringLiteral("^(?:optional\\s+)?plugin\\s+(\\S+)"));
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        const auto m = re.match(line);
        if (m.hasMatch())
            return m.captured(1);
    }
    return {};
}

} // namespace

QJSValue NativeBindings::load(const QString& request)
{
    const QString name = request.mid(5).trimmed(); // strip "qore:"
    if (name.isEmpty() || !QRegularExpression(QStringLiteral("^[a-z][a-z0-9]*$"))
                               .match(name).hasMatch()) {
        m_engine.throwError(QJSValue::URIError,
            QStringLiteral("require: invalid binding module name in '%1'").arg(request));
        return QJSValue::UndefinedValue;
    }

    if (m_cache.contains(name))
        return m_cache.value(name);

    // Statically linked modules first (WebAssembly host: no dlopen). Same
    // entrypoint contract as a plugin's .so, called directly.
    const auto it = builtinTable().constFind(name);
    if (it != builtinTable().constEnd()) {
        QJSValue ns = it.value()(&m_engine, m_tracker);
        m_cache.insert(name, ns);
        return ns;
    }

    // Resolve Qore/<Seg>/ under the engine's QML import paths (the same dirs
    // `import Qore.<Seg>` uses; the host already adds <exe-dir>/qml). The on-disk
    // segment matches the QML URI capitalization (Qore/Network, Qore/Sql,
    // Qore/DBus), which isn't derivable from the lowercase require name (DBus is
    // an acronym), so we match the subdirectory case-insensitively.
    QString soPath;
    const auto importPaths = m_engine.importPathList();
    for (const QString& base : importPaths) {
        const QDir qoreDir(QDir(base).filePath(QStringLiteral("Qore")));
        if (!qoreDir.exists())
            continue;
        QString seg;
        const auto subdirs = qoreDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString& sub : subdirs) {
            if (sub.compare(name, Qt::CaseInsensitive) == 0) {
                seg = sub;
                break;
            }
        }
        if (seg.isEmpty())
            continue;
        const QString dir = qoreDir.filePath(seg);
        const QString qmldir = QDir(dir).filePath(QStringLiteral("qmldir"));
        // A require-only shim (no QML door, e.g. qore:lognet — the QML door is
        // a separate module) ships no qmldir, so `import Qore.<Seg>` stays
        // "not installed"; its library is named libqore-<name>.so by
        // convention.
        const QString plugin = QFile::exists(qmldir)
            ? pluginNameFromQmldir(qmldir)
            : QStringLiteral("qore-") + name;
        if (plugin.isEmpty())
            continue;
        const QString candidate =
            QDir(dir).filePath(QStringLiteral("lib") + plugin + QStringLiteral(".so"));
        if (QFile::exists(candidate)) {
            soPath = candidate;
            break;
        }
    }

    if (soPath.isEmpty()) {
        m_engine.throwError(QJSValue::URIError,
            QStringLiteral("require('%1'): binding module '%2' not shipped in this build")
                .arg(request, name));
        return QJSValue::UndefinedValue;
    }

    QLibrary lib(soPath);
    if (!lib.load()) {
        m_engine.throwError(QStringLiteral("require('%1'): failed to load %2: %3")
                                .arg(request, soPath, lib.errorString()));
        return QJSValue::UndefinedValue;
    }

    auto fn = reinterpret_cast<RegisterFn>(lib.resolve("qorejs_register_module"));
    if (!fn) {
        m_engine.throwError(QStringLiteral(
            "require('%1'): %2 has no qorejs_register_module entrypoint")
                                .arg(request, soPath));
        return QJSValue::UndefinedValue;
    }

    QJSValue ns = fn(&m_engine, m_tracker);
    m_cache.insert(name, ns);
    return ns;
}
