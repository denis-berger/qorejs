#include "register-all.h"

#include "js-command-line-option.h"
#include "js-command-line-parser.h"
#include "js-cryptographic-hash.h"
#include "js-message-authentication-code.h"
#include "js-data-stream.h"
#include "js-date-time.h"
#include "js-dir.h"
#include "js-elapsed-timer.h"
#include "js-file.h"
#include "js-locale.h"
#include "js-file-info.h"
#include "js-file-system-watcher.h"
#include "js-io-device.h"
#include "js-keys.h"
// Qt for WebAssembly has no QProcess.
#ifndef Q_OS_WASM
#include "js-process.h"
#endif
#include "js-regular-expression.h"
#include "js-save-file.h"
#include "js-settings.h"
#include "js-standard-paths.h"
#include "js-storage-info.h"
#include "js-sys-info.h"
#include "js-temporary-dir.h"
#include "js-temporary-file.h"
#include "js-text-stream.h"
#include "js-timer.h"
#include "js-xml-stream.h"
#include "js-url.h"
#include "register-util.h"

#include <QQmlEngine>

// -----------------------------------------------------------------------------

void registerQtBindings(QQmlEngine& engine, EventTracker& tracker)
{
    // Two trackers on one thread would count wrongly without a word.
    static thread_local EventTracker* s_boundTracker = nullptr;
    if (s_boundTracker && s_boundTracker != &tracker)
        qWarning("registerQtBindings: a different EventTracker is already bound on "
                 "this thread; all engines on a thread must share one tracker "
                 "(CLAUDE.md quirk #22)");
    s_boundTracker = &tracker;

    JsCommandLineParser::setTracker(&tracker);
    JsTimer::setTracker(&tracker);
    JsFileSystemWatcher::setTracker(&tracker);

    auto g = engine.globalObject();
    g.setProperty("QIODevice",           engine.newQMetaObject(&JsIoDevice::staticMetaObject));
    g.setProperty("QFile",               engine.newQMetaObject(&JsFile::staticMetaObject));
#ifndef Q_OS_WASM
    g.setProperty("QProcess",            engine.newQMetaObject(&JsProcess::staticMetaObject));
#endif
    g.setProperty("QDir",                engine.newQMetaObject(&JsDir::staticMetaObject));
    g.setProperty("QFileInfo",           engine.newQMetaObject(&JsFileInfo::staticMetaObject));
    g.setProperty("QFileSystemWatcher",  engine.newQMetaObject(&JsFileSystemWatcher::staticMetaObject));

    auto* sysInfo = new JsSysInfo(&engine);
    QQmlEngine::setObjectOwnership(sysInfo, QQmlEngine::CppOwnership);

    g.setProperty("QSysInfo",            engine.newQObject(sysInfo));
    g.setProperty("QTimer",              engine.newQMetaObject(&JsTimer::staticMetaObject));
    g.setProperty("QUrl",               engine.newQMetaObject(&JsUrl::staticMetaObject));
    g.setProperty("QDateTime",          engine.newQMetaObject(&JsDateTime::staticMetaObject));
    g.setProperty("QElapsedTimer",      engine.newQMetaObject(&JsElapsedTimer::staticMetaObject));
    g.setProperty("QLocale",            engine.newQMetaObject(&JsLocale::staticMetaObject));
    g.setProperty("QDataStream",        engine.newQMetaObject(&JsDataStream::staticMetaObject));
    g.setProperty("QXmlStreamReader",   engine.newQMetaObject(&JsXmlStreamReader::staticMetaObject));
    g.setProperty("QXmlStreamWriter",   engine.newQMetaObject(&JsXmlStreamWriter::staticMetaObject));
    g.setProperty("QRegularExpression", engine.newQMetaObject(&JsRegularExpression::staticMetaObject));

    g.setProperty("QCommandLineParser", engine.newQMetaObject(&JsCommandLineParser::staticMetaObject));
    g.setProperty("QCommandLineOption", engine.newQMetaObject(&JsCommandLineOption::staticMetaObject));

    g.setProperty("QSettings",          engine.newQMetaObject(&JsSettings::staticMetaObject));
    g.setProperty("QTextStream",        engine.newQMetaObject(&JsTextStream::staticMetaObject));
    g.setProperty("QCryptographicHash", engine.newQMetaObject(&JsCryptographicHash::staticMetaObject));
    g.setProperty("QMessageAuthenticationCode",
                  engine.newQMetaObject(&JsMessageAuthenticationCode::staticMetaObject));
    g.setProperty("QTemporaryFile",     engine.newQMetaObject(&JsTemporaryFile::staticMetaObject));
    g.setProperty("QTemporaryDir",      engine.newQMetaObject(&JsTemporaryDir::staticMetaObject));
    g.setProperty("QStorageInfo",       engine.newQMetaObject(&JsStorageInfo::staticMetaObject));
    g.setProperty("QSaveFile",          engine.newQMetaObject(&JsSaveFile::staticMetaObject));

    // For both JS and QML.
    g.setProperty("Key", engine.newQMetaObject(&JsKeys::staticMetaObject));
    g.setProperty("Mod", engine.newQMetaObject(&JsKeys::staticMetaObject));

    // newQObject() does not bring the enums along (quirk #21).
    auto* sp = new JsStandardPaths(&engine);
    QQmlEngine::setObjectOwnership(sp, QQmlEngine::CppOwnership);

    QJSValue spVal = engine.newQObject(sp);
    copyEnumsToJsValue(spVal, &JsStandardPaths::staticMetaObject);
    g.setProperty("QStandardPaths", spVal);

    // V4 calls no static functions of a class.
    engine.evaluate(
        "QCryptographicHash.hash = function(data, algo) {"
        "  var h = new QCryptographicHash(algo);"
        "  h.addData(data);"
        "  return h.result();"
        "};"
        "QCryptographicHash.hashHex = function(data, algo) {"
        "  var h = new QCryptographicHash(algo);"
        "  h.addData(data);"
        "  return h.resultHex();"
        "};"
        "QMessageAuthenticationCode.hash = function(message, key, algo) {"
        "  var m = new QMessageAuthenticationCode(algo, key);"
        "  m.addData(message);"
        "  return m.result();"
        "};"
        "QMessageAuthenticationCode.hashHex = function(message, key, algo) {"
        "  var m = new QMessageAuthenticationCode(algo, key);"
        "  m.addData(message);"
        "  return m.resultHex();"
        "};"
    );
}
