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

// In a function: so it exists when a static object of another file registers a module.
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

    // An install. QOREJS_QML_RELDIR is its module directory relative to its prefix, set by CMake
    // ("lib/x86_64-linux-gnu/qt6/qml"). Under /usr that is Qt's own.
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

// The library of a module: qt_add_qml_module() names it after PLUGIN_TARGET.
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

    const auto it = builtinTable().constFind(name);
    if (it != builtinTable().constEnd()) {
        QJSValue ns = it.value()(&m_engine, m_tracker);
        m_cache.insert(name, ns);
        return ns;
    }

    // Qore/<Seg>/ on the import paths. It is spelled like the module (Network, DBus), which the
    // lowercase name does not tell, so case is ignored.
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
        // One that cannot be imported (qore:lognet) has no qmldir. By convention it is
        // libqore-<name>.so.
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
