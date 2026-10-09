#include "wui-in-page-channel.h"

#include <QMetaObject>

#include <emscripten.h>
#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <string>

static WuiInPageChannel* s_instance = nullptr;

WuiInPageChannel::WuiInPageChannel(QObject* parent) : QObject(parent)
{
    s_instance = this;
    // Install the page -> engine entry point ourselves, from inside the module
    // (`Module` is in scope here), and drain what the page queued meanwhile.
    // The page can't wait for qtLoad() to resolve: that lands seconds after
    // main(), past WuiSync's env-handshake timeout, so a reply held until then
    // arrives as an "unexpected env" and the first dump goes out without it.
    EM_ASM({
        var send = function (t) { Module.qoreWuiSend(String(t)); };
        var queued = window.__qoreWuiPending || [];
        window.__qoreWuiSend = send;
        queued.splice(0).forEach(send);
    });
}

WuiInPageChannel::~WuiInPageChannel()
{
    if (s_instance == this)
        s_instance = nullptr;
}

WuiInPageChannel* WuiInPageChannel::instance()
{
    return s_instance;
}

void WuiInPageChannel::send(const QString& text)
{
    // The page installs the receiver BEFORE booting the module (qtLoad runs
    // main() — and so the first schema/dump frames — before it resolves); a
    // missing hook means the page isn't the in-page host, so drop silently.
    const emscripten::val hook = emscripten::val::global("window")["__qoreWuiOnFrame"];
    if (hook.typeOf().as<std::string>() == "function")
        hook(text.toStdString());
}

// Page -> engine (the embind export behind window.__qoreWuiSend). Delivered on
// a LATER event-loop turn, like a socket: the page usually answers inside an
// outbound send() (env request -> env reply), and emitting synchronously there
// would re-enter WuiSync mid-send. Queued delivery keeps arrival order.
static void qoreWuiSend(const std::string& text)
{
    if (!s_instance)
        return;
    const QString frame = QString::fromStdString(text);
    QMetaObject::invokeMethod(s_instance, [frame] {
        if (s_instance)
            emit s_instance->message(frame);
    }, Qt::QueuedConnection);
}

EMSCRIPTEN_BINDINGS(qore_wui_bridge)
{
    emscripten::function("qoreWuiSend", &qoreWuiSend);
}
