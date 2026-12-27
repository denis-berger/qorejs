#include "wasm-mode.h"

// Q_OS_WASM comes from Qt's platform detection — pull in QtGlobal BEFORE the
// guard or the whole file silently compiles empty (wasm-mode.h includes no
// Qt headers of its own).
#include <QtGlobal>

#ifdef Q_OS_WASM

#include "js-web-socket.h"
#include "in-page-socket.h"
#include "native-bindings.h"
#include "remote-mode.h"
#include "wasm-fs.h"
#include "wasm-page.h"
#include "wui-in-page-channel.h"

#include <emscripten/val.h>
#include <string>
#include <QJSValue>
#include <QString>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QUrl>

class EventTracker;

// -------------------------------------------------------------------------

// Builtin 'qore:httpserver' under wasm: the WebSocket CLIENT only, mirroring
// httpserver-entrypoint.cpp's namespace construction. js-http-server.* is
// desktop-only (no Qt6::HttpServer on wasm, and a listening server can't exist
// in a browser tab anyway — remote-state-host.js's require line works as-is).
static QJSValue registerHttpserverModule(QQmlEngine* engine, EventTracker* tracker)
{
    JsWebSocketClient::setTracker(tracker);

    QJSValue ns = engine->newObject();
    ns.setProperty(QStringLiteral("WebSocket"),
                   engine->newQMetaObject(&JsWebSocketClient::staticMetaObject));
    return ns;
}

void registerWasmBuiltinModules()
{
    NativeBindings::registerBuiltin(QStringLiteral("httpserver"),
                                    &registerHttpserverModule);
}

// -------------------------------------------------------------------------

// One `?name=value` from the page URL (percent-decoded), or `fallback`.
static QString queryParam(const QString& name, const QString& fallback)
{
    const QString search = QString::fromStdString(
        emscripten::val::global("location")["search"].as<std::string>());
    const QRegularExpression re(
        QStringLiteral("[?&]%1=([^&]+)").arg(QRegularExpression::escape(name)));
    const auto m = re.match(search);
    return m.hasMatch() ? QUrl::fromPercentEncoding(m.captured(1).toUtf8())
                        : fallback;
}

QString wasmDeviceUrl()
{
    // ?ws=host:port (or a full ws:// URL) on the page. wui-wasm.html writes it
    // back as a full URL before boot (default: the device that served the
    // page), so this fallback only covers a page that doesn't — it matches the
    // spike recipe's desktop `--serve-state 127.0.0.1:4242`.
    return queryParam(QStringLiteral("ws"), QStringLiteral("127.0.0.1:4242"));
}

QString wasmAppParam()
{
    const emscripten::val app = emscripten::val::global("window")["__qoreApp"];
    if (app.typeOf().as<std::string>() == "string")
        return QString::fromStdString(app.as<std::string>());
    return queryParam(QStringLiteral("app"), QString());
}

QString wasmDocParam()
{
    return queryParam(QStringLiteral("doc"),
                      QStringLiteral("qrc:/wui-spike/device-app.qml"));
}

// -------------------------------------------------------------------------

int runWasmSpike(QQmlEngine& engine, EventTracker& tracker)
{
    Q_UNUSED(tracker);
    return runEmbeddedJsHost(engine, QStringLiteral(":/qorejs/wasm-spike.js"));
}

// The in-page channel as the global `WuiChannel`, which the host script hands
// to the Wui document as its Page.channel. Engine-parented: lives as long as
// the page does.
static void installWuiChannel(QQmlEngine& engine)
{
    auto* channel = new WuiInPageChannel(QString(), &engine);
    QQmlEngine::setObjectOwnership(channel, QQmlEngine::CppOwnership);
    engine.globalObject().setProperty(QStringLiteral("WuiChannel"),
                                      engine.newQObject(channel));
}

int runWasmWui(QQmlEngine& engine, EventTracker& tracker)
{
    Q_UNUSED(tracker);
    auto* channels = new WuiInPageChannels(&engine);
    QQmlEngine::setObjectOwnership(channels, QQmlEngine::CppOwnership);
    engine.globalObject().setProperty(QStringLiteral("WuiChannels"),
                                      engine.newQObject(channels));
    return runEmbeddedJsHost(engine, QStringLiteral(":/qorejs/wasm-wui.js"));
}

int runWasmRemoteState(QQmlEngine& engine, EventTracker& tracker)
{
    installWuiChannel(engine);
    auto* fs = new WasmFs(&engine);   // remote-state-host.js flushes its cache
    QQmlEngine::setObjectOwnership(fs, QQmlEngine::CppOwnership);
    engine.globalObject().setProperty(QStringLiteral("WasmFs"),
                                      engine.newQObject(fs));
    auto* page = new WasmPage(&engine);   // ... and reports a refused token
    QQmlEngine::setObjectOwnership(page, QQmlEngine::CppOwnership);
    engine.globalObject().setProperty(QStringLiteral("WasmPage"),
                                      engine.newQObject(page));
    auto* ble = new InPageSocket(&engine);   // the `ble:` link kind (§8.3)
    QQmlEngine::setObjectOwnership(ble, QQmlEngine::CppOwnership);
    engine.globalObject().setProperty(QStringLiteral("BleLink"),
                                      engine.newQObject(ble));
    return runRemoteState(engine, tracker);   // the real remote-state-host.js
}

#endif // Q_OS_WASM
