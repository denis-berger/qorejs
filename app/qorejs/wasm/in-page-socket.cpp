#include "in-page-socket.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>

#include <emscripten.h>
#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <string>

static InPageSocket* s_instance = nullptr;

InPageSocket::InPageSocket(QObject* parent) : QObject(parent)
{
    s_instance = this;
    // The page -> engine entry points, installed from inside the module
    // (`Module` is in scope here), like WuiInPageChannel's. The object
    // literal sits in parentheses: EM_ASM is a macro, and a top-level comma
    // would split its argument.
    EM_ASM({
        window.__qoreBleIn = ({
            connected: function (info) { Module.qoreBleConnected(JSON.stringify(info || {})); },
            message: function (t) { Module.qoreBleMessage(String(t)); },
            closed: function (c, r) { Module.qoreBleClosed(c | 0, String(r || "")); },
            error: function (t) { Module.qoreBleError(String(t)); }
        });
    });
}

InPageSocket::~InPageSocket()
{
    if (s_instance == this)
        s_instance = nullptr;
}

InPageSocket* InPageSocket::instance()
{
    return s_instance;
}

// A page hook by name; undefined when the page is not the BLE host.
static emscripten::val hook(const char* name)
{
    return emscripten::val::global("window")[name];
}

static bool callable(const emscripten::val& f)
{
    return f.typeOf().as<std::string>() == "function";
}

void InPageSocket::open(const QString& url, const QVariantMap& options)
{
    Q_UNUSED(options);
    m_url = url;
    const emscripten::val f = hook("__qoreBleOpen");
    if (callable(f)) {
        f(url.toStdString());
        return;
    }
    QMetaObject::invokeMethod(this, [this] {
        emit error(QStringLiteral("this page has no BLE host (__qoreBleOpen)"));
    }, Qt::QueuedConnection);
}

void InPageSocket::send(const QString& text)
{
    const emscripten::val f = hook("__qoreBleSend");
    if (callable(f))
        f(text.toStdString());
}

void InPageSocket::close(int code, const QString& reason)
{
    const emscripten::val f = hook("__qoreBleClose");
    if (callable(f))
        f(code, reason.toStdString());
}

template <typename Fn>
static void later(Fn fn)
{
    if (!s_instance)
        return;
    QMetaObject::invokeMethod(s_instance, [fn] {
        if (s_instance)
            fn(s_instance);
    }, Qt::QueuedConnection);
}

static void qoreBleConnected(const std::string& info)
{
    const QVariantMap map = QJsonDocument::fromJson(QByteArray::fromStdString(info))
                                .object().toVariantMap();
    later([map](InPageSocket* s) {
        s->setLinkInfo(map);
        emit s->connected();
    });
}

static void qoreBleMessage(const std::string& text)
{
    const QString frame = QString::fromStdString(text);
    later([frame](InPageSocket* s) { emit s->message(frame); });
}

static void qoreBleClosed(int code, const std::string& reason)
{
    const QString r = QString::fromStdString(reason);
    later([code, r](InPageSocket* s) {
        s->setLinkInfo({});
        emit s->closed(code, r);
    });
}

static void qoreBleError(const std::string& text)
{
    const QString e = QString::fromStdString(text);
    later([e](InPageSocket* s) { emit s->error(e); });
}

EMSCRIPTEN_BINDINGS(qore_ble_bridge)
{
    emscripten::function("qoreBleConnected", &qoreBleConnected);
    emscripten::function("qoreBleMessage", &qoreBleMessage);
    emscripten::function("qoreBleClosed", &qoreBleClosed);
    emscripten::function("qoreBleError", &qoreBleError);
}
