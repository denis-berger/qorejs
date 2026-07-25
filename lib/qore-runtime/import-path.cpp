#include "import-path.h"

#include <QDir>
#include <QQmlEngine>

void ImportPathHelper::add(const QString& path)
{
    if (path.isEmpty())
        return;
    m_engine.addImportPath(QDir(path).absolutePath());
}

void installAddImportPath(QQmlEngine& engine)
{
    auto* helper = new ImportPathHelper(engine, &engine);
    QJSValue helperJs = engine.newQObject(helper);
    QJSValue factory = engine.evaluate(QStringLiteral(R"JS(
        (function(h){
            return function addImportPath(p){ h.add(p); };
        })
    )JS"));
    engine.globalObject().setProperty(QStringLiteral("addImportPath"),
                                      factory.call({ helperJs }));
}
