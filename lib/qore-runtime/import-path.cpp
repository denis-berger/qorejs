#include "import-path.h"

#include <QDir>
#include <QQmlEngine>
#include <QStringList>

void ImportPathHelper::add(const QString& path)
{
    if (path.isEmpty())
        return;
    m_engine.addImportPath(QDir(path).absolutePath());
}

QStringList ImportPathHelper::paths() const
{
    return m_engine.importPathList();
}

void installAddImportPath(QQmlEngine& engine)
{
    auto* helper = new ImportPathHelper(engine, &engine);
    QJSValue helperJs = engine.newQObject(helper);
    QJSValue factory = engine.evaluate(QStringLiteral(R"JS(
        (function(h){
            return {
                addImportPath: function(p){ h.add(p); },
                importPaths: function(){ return h.paths(); }
            };
        })
    )JS"));
    const QJSValue globals = factory.call({ helperJs });
    engine.globalObject().setProperty(QStringLiteral("addImportPath"),
                                      globals.property(QStringLiteral("addImportPath")));
    engine.globalObject().setProperty(QStringLiteral("importPaths"),
                                      globals.property(QStringLiteral("importPaths")));
}
