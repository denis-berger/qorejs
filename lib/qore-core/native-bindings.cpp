#include "native-bindings.h"

#include <QDir>
#include <QFile>
#include <QLibrary>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QTextStream>

// Plugin entrypoint contract (see native-bindings.h).
using RegisterFn = QJSValue (*)(QQmlEngine*, EventTracker*);

namespace {

// 'serial' -> 'Serial'. The QML URI segment and on-disk dir are capitalized
// (Qore/Serial), matching the qt_add_qml_module URI `Qore.Serial`.
QString moduleSegment(const QString& name)
{
    QString s = name;
    if (!s.isEmpty())
        s[0] = s[0].toUpper();
    return s;
}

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

    const QString seg = moduleSegment(name);

    // Resolve Qore/<Seg>/ under the engine's QML import paths (the same dirs
    // `import Qore.<Seg>` uses; the host already adds <exe-dir>/qml).
    QString soPath;
    const auto importPaths = m_engine.importPathList();
    for (const QString& base : importPaths) {
        const QString dir = QDir(base).filePath(QStringLiteral("Qore/") + seg);
        const QString qmldir = QDir(dir).filePath(QStringLiteral("qmldir"));
        if (!QFile::exists(qmldir))
            continue;
        const QString plugin = pluginNameFromQmldir(qmldir);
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
