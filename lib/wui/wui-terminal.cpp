#include "wui-terminal.h"
#include "wui-page.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaMethod>
#include <QtEndian>

#include <algorithm>
#include <cstring>

namespace {

// The same limits as TuiTerminal has: the size is what a browser says.
constexpr int kMaxColumns = 1000;
constexpr int kMaxRows = 500;

constexpr int kGatherMs = 16;                   // one message per picture is enough
constexpr qint64 kMaxAhead = 256 * 1024;        // sent, and not shown yet
constexpr qsizetype kMaxPending = 1024 * 1024;  // waiting behind that
constexpr qsizetype kMaxHistory = 64 * 1024;
constexpr qsizetype kMaxTyped = 64 * 1024;

} // namespace

// ------------------------------------------------------------------ device --

WuiTerminalDevice::WuiTerminalDevice(WuiTerminal* terminal)
    : QIODevice(terminal)
    , m_terminal(terminal)
{
    open(QIODevice::ReadWrite | QIODevice::Unbuffered);
}

void WuiTerminalDevice::send(Frame type, const QByteArray& payload)
{
    const bool read = isSignalConnected(QMetaMethod::fromSignal(&QIODevice::readyRead));
    if (type == Handshake)
        m_in.clear();
    else if (!read)
        return;
    char header[5] = {char(type)};
    qToBigEndian(quint32(payload.size()), header + 1);
    m_in.append(header, sizeof header).append(payload);
    if (read)
        emit readyRead();
}

void WuiTerminalDevice::hangUp()
{
    m_terminal = nullptr;
    emit readChannelFinished();
}

qint64 WuiTerminalDevice::readData(char* data, qint64 max)
{
    const qint64 n = std::min<qint64>(max, m_in.size());
    std::memcpy(data, m_in.constData(), size_t(n));
    m_in.remove(0, n);
    return n;
}

qint64 WuiTerminalDevice::writeData(const char* data, qint64 size)
{
    if (m_terminal)
        m_terminal->show(QByteArray(data, size));
    return size;
}

// A handshake may have come before its reader. Qt can hold its connection lock here,
// hence not at once.
void WuiTerminalDevice::connectNotify(const QMetaMethod& signal)
{
    if (signal != QMetaMethod::fromSignal(&QIODevice::readyRead))
        return;
    QMetaObject::invokeMethod(this, [this] {
        if (!m_in.isEmpty())
            emit readyRead();
    }, Qt::QueuedConnection);
}

// ----------------------------------------------------------------- element --

WuiTerminal::WuiTerminal(QObject* parent)
    : WuiElement(parent)
    , m_decoder(QStringDecoder::Utf8)
{
    setProperty("tag", QStringLiteral("qore-terminal"));
    setProperty("hook", QStringLiteral("qore.terminal"));
    setProperty("scripts", QStringList{QStringLiteral("/_qore/mod/Wui/terminal.js")});
    setProperty("styles", QStringList{QStringLiteral("/_qore/mod/Wui/terminal.css")});
    setProperty("tabIndex", -1);        // for focus(): the hook passes it on

    m_flushTimer.setSingleShot(true);
    connect(&m_flushTimer, &QTimer::timeout, this, &WuiTerminal::flush);

    connect(this, &WuiTerminal::_opened, this, [this](const QVariant& size) {
        auto* page = qobject_cast<WuiPage*>(findPage());
        if (!page || !takeSize(size))
            return;
        if (page->isBroadcast()) {
            if (!std::exchange(m_refusalLogged, true))
                qWarning("Wui: a Terminal has one browser, a page with `broadcast` many — not shown");
            push(QStringLiteral("refused"), QStringLiteral("no terminal on a page for all browsers"),
                 page->actingViewer());
            return;
        }
        if (m_page != page) {
            m_page = page;
            connect(page, &WuiPage::viewersChanged, this, [this] {
                if (m_page && m_page->viewers() == 0)
                    leave();
            });
        }
        m_open = true;
        start();
    });
    connect(this, &WuiTerminal::_resized, this, [this](const QVariant& size) {
        if (m_open && takeSize(size) && m_device)
            m_device->send(WuiTerminalDevice::Resize, sizeAsJson(false));
    });
    connect(this, &WuiTerminal::_typed, this, [this](const QVariant& text) {
        if (!m_open || text.metaType() != QMetaType::fromType<QString>())
            return;
        const QString s = text.toString().left(kMaxTyped);
        if (m_device)
            m_device->send(WuiTerminalDevice::Keys, s.toUtf8());
        emit typed(s);
    });
    connect(this, &WuiTerminal::_shown, this, [this](const QVariant& length) {
        const double n = length.toDouble();
        if (!(n >= 0))
            return;                     // not a number, either
        // One that has just started anew may count what was on its way before that.
        m_shown = qint64(std::clamp(n, double(m_shown), double(m_sent)));
        if (!m_lost)
            scheduleFlush();
        else if (m_sent - m_shown < kMaxAhead / 2)
            start();
    });
}

WuiTerminal::~WuiTerminal()
{
    if (m_device)
        m_device->hangUp();
}

QObject* WuiTerminal::device()
{
    if (!m_device) {
        m_device = new WuiTerminalDevice(this);
        // It went with the Screen that had it. The next one gets another.
        connect(m_device, &QObject::destroyed, this, &WuiTerminal::deviceChanged, Qt::QueuedConnection);
        if (m_open)
            m_device->send(WuiTerminalDevice::Handshake, sizeAsJson(true));
    }
    return m_device;
}

// -----------------------------------------------------------------------------

void WuiTerminal::write(const QJSValue& data)
{
    QByteArray bytes;
    const QVariant value = data.toVariant();
    if (data.isString()) {
        bytes = data.toString().toUtf8();
    } else if (value.metaType() == QMetaType::fromType<QByteArray>()) {
        bytes = value.toByteArray();
    } else if (data.property("buffer").toVariant().metaType() == QMetaType::fromType<QByteArray>()) {
        bytes = data.property("buffer").toVariant().toByteArray()
                    .mid(data.property("byteOffset").toInt(), data.property("byteLength").toInt());
    } else {
        qWarning("Wui.Terminal: write() takes a string, an ArrayBuffer or a typed array");
        return;
    }

    m_history += bytes;
    if (m_history.size() > kMaxHistory) {
        // From the start of a line, not from inside an escape sequence.
        const qsizetype cut = m_history.size() - kMaxHistory;
        const qsizetype line = m_history.indexOf('\n', cut - 1);
        m_history.remove(0, line < 0 ? cut : line + 1);
    }
    show(bytes);
}

void WuiTerminal::show(const QByteArray& bytes)
{
    if (!m_open || m_lost)
        return;
    m_pending += bytes;
    if (m_pending.size() > kMaxPending) {
        // The browser is that far behind. When it has caught up it starts anew.
        m_pending = {};
        m_lost = true;
        return;
    }
    scheduleFlush();
}

// -----------------------------------------------------------------------------

bool WuiTerminal::takeSize(const QVariant& size)
{
    const QVariantMap m = size.toMap();
    const QSize s(std::clamp(m.value(QStringLiteral("cols")).toInt(), 0, kMaxColumns),
                  std::clamp(m.value(QStringLiteral("rows")).toInt(), 0, kMaxRows));
    if (s.isEmpty())
        return false;
    if (s != m_size) {
        m_size = s;
        emit sizeChanged();
    }
    return true;
}

QByteArray WuiTerminal::sizeAsJson(bool withColors) const
{
    QJsonObject o{{QStringLiteral("cols"), m_size.width()}, {QStringLiteral("rows"), m_size.height()}};
    if (withColors)
        o.insert(QStringLiteral("tier"), QStringLiteral("truecolor"));
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

// An empty screen in the browser, and everything from there.
void WuiTerminal::start()
{
    m_pending = m_history;
    m_decoder.resetState();
    m_sent = m_shown = 0;
    m_lost = false;
    push(QStringLiteral("reset"));
    scheduleFlush();
    if (m_device)
        m_device->send(WuiTerminalDevice::Handshake, sizeAsJson(true));
}

void WuiTerminal::leave()
{
    m_open = false;
    m_pending = {};
    m_flushTimer.stop();
}

void WuiTerminal::scheduleFlush()
{
    if (m_pending.isEmpty() || m_flushTimer.isActive() || m_sent - m_shown > kMaxAhead)
        return;
    // At once after a pause: the answer to a key must not wait.
    const qint64 since = m_sinceFlush.isValid() ? m_sinceFlush.elapsed() : kGatherMs;
    m_flushTimer.start(int(std::max<qint64>(0, kGatherMs - since)));
}

void WuiTerminal::flush()
{
    if (!m_open || m_pending.isEmpty())
        return;
    const QString text = m_decoder.decode(m_pending);
    m_pending = {};
    m_sinceFlush.start();
    if (text.isEmpty())
        return;                 // half a character
    m_sent += text.size();
    push(QStringLiteral("out"), text);
}
