#include "wui-in-page-channel.h"

#include <QMetaObject>
#include <QQmlEngine>

#include <emscripten.h>
#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <string>

static QHash<QString, WuiInPageChannel*>& channels()
{
    static QHash<QString, WuiInPageChannel*> live;
    return live;
}

WuiInPageChannel::WuiInPageChannel(const QString& id, QObject* parent)
    : QObject(parent), m_id(id)
{
    channels().insert(m_id, this);
    // Install the page -> engine entry point ourselves, from inside the module
    // (`Module` is in scope here), and drain what the page queued meanwhile, as
    // lists of arguments.
    // The page can't wait for qtLoad() to resolve: that lands seconds after
    // main(), past WuiSync's env-handshake timeout, so a reply held until then
    // arrives as an "unexpected env" and the first dump goes out without it.
    EM_ASM({
        var send = function (text, id) { Module.qoreWuiSend(String(text), id === undefined ? "" : String(id)); };
        var queued = window.__qoreWuiPending || [];
        window.__qoreWuiSend = send;
        queued.splice(0).forEach(function (args) { send(args[0], args[1]); });
    });
}

WuiInPageChannel::~WuiInPageChannel()
{
    if (find(m_id) == this)
        channels().remove(m_id);
}

WuiInPageChannel* WuiInPageChannel::find(const QString& id)
{
    return channels().value(id);
}

void WuiInPageChannel::send(const QString& text)
{
    // The page installs the receiver BEFORE booting the module (qtLoad runs
    // main() — and so the first schema/dump frames — before it resolves); a
    // missing hook means the page isn't the in-page host, so drop silently.
    const emscripten::val hook = emscripten::val::global("window")["__qoreWuiOnFrame"];
    if (hook.typeOf().as<std::string>() == "function")
        hook(text.toStdString(), m_id.toStdString());
}

QObject* WuiInPageChannels::make(const QString& id)
{
    auto* channel = new WuiInPageChannel(id, this);
    QQmlEngine::setObjectOwnership(channel, QQmlEngine::CppOwnership);
    return channel;
}

void WuiInPageChannels::drop(const QString& id)
{
    if (WuiInPageChannel* channel = WuiInPageChannel::find(id))
        channel->deleteLater();
}

// Page -> engine (the embind export behind window.__qoreWuiSend). Delivered on
// a LATER event-loop turn, like a socket: the page usually answers inside an
// outbound send() (env request -> env reply), and emitting synchronously there
// would re-enter WuiSync mid-send. Queued delivery keeps arrival order, and Qt
// drops it with the channel.
static void qoreWuiSend(const std::string& text, const std::string& id)
{
    WuiInPageChannel* channel = WuiInPageChannel::find(QString::fromStdString(id));
    if (!channel)
        return;
    const QString frame = QString::fromStdString(text);
    QMetaObject::invokeMethod(channel, [channel, frame] { emit channel->message(frame); },
                              Qt::QueuedConnection);
}

EMSCRIPTEN_BINDINGS(qore_wui_bridge)
{
    emscripten::function("qoreWuiSend", &qoreWuiSend);
}
