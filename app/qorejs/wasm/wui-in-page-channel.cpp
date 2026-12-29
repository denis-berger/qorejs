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
    // Installed from in here, where `Module` is known, and then given what the page has queued. It
    // cannot wait for qtLoad(): that resolves seconds after main(), when WuiSync has given up on the
    // answer to `env`.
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
    // The page installs it before it loads the module, as the first frames come from main(). A page
    // that has none does not want them.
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

// window.__qoreWuiSend. Queued, like a socket: the page often answers within send(), and WuiSync is
// not ready for that. The order stays, and Qt drops what is queued together with the channel.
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
