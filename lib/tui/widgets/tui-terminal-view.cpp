#include "tui-terminal-view.h"

#include <QMetaType>
#include <QVariant>

#include <optional>

// -----------------------------------------------------------------------------

// The widget has no intrinsic content — it is allocated its space and learns the
// size in paint()/cursorInfo(). The measure func reports 0 on both axes so Yoga
// flex/fill (the same scrollMeasureSize idiom TextEdit uses) decides everything.
static YGSize terminalMeasureFunc(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                                  float availH, YGMeasureMode hMode)
{
    auto* self = static_cast<TuiTerminalView*>(YGNodeGetContext(node));
    if (!self)
        return {0, 0};
    return tui::scrollMeasureSize(0, 0, self->scrollFillWidth(), self->scrollFillHeight(),
                                  {availW, wMode, availH, hMode});
}

// -----------------------------------------------------------------------------

TuiTerminalView::TuiTerminalView(QObject* parent)
    : TuiItem(parent)
{
    YGNodeSetMeasureFunc(yogaNode(), terminalMeasureFunc);
}

void TuiTerminalView::setScrollback(int n)
{
    if (n < 0) n = 0;
    if (m_scrollback == n)
        return;
    m_scrollback = n;
    m_parser.setMaxScrollback(n);
    m_scrollOff = qMin(m_scrollOff, m_parser.scrollbackSize());
    scheduleRender();
    emit scrollbackChanged();
}

void TuiTerminalView::setNewline(const QString& v)
{
    if (m_newline == v)
        return;
    m_newline = v;
    emit newlineChanged();
}

// -----------------------------------------------------------------------------

void TuiTerminalView::fitParser()
{
    const QSize size = contentRect().size();
    if (!size.isEmpty() && (m_parser.cols() != size.width() || m_parser.rows() != size.height()))
        m_parser.resize(size.width(), size.height());
    m_scrollOff = qMin(m_scrollOff, m_parser.scrollbackSize());
}

// -----------------------------------------------------------------------------

void TuiTerminalView::paint(tui::CellBuffer& buf, tui::ColorTier /*tier*/)
{
    const QRect area = contentRect();
    if (!isVisible() || area.isEmpty())
        return;
    // The widget has no intrinsic content, so it learns its dimensions here rather
    // than from a Yoga measure func.
    fitParser();
    if (m_scrollOff == 0) {
        buf.blit(m_parser.screen(), 0, 0, area.x(), area.y(), area.width(), area.height());
    } else {
        m_parser.blitViewport(m_view, m_scrollOff, area.height());
        buf.blit(m_view, 0, 0, area.x(), area.y(), area.width(), area.height());
    }
}

bool TuiTerminalView::cursorInfo(int& col, int& row, int& shapeCode) const
{
    const QRect area = contentRect();
    if (!isVisible() || area.isEmpty() || !hasActiveFocus())
        return false;
    if (m_scrollOff > 0)
        return false;   // hide the hardware cursor while paging history
    const auto c = m_parser.cursor();
    if (!c.visible || c.col >= area.width() || c.row >= area.height())
        return false;
    col = area.x() + c.col;
    row = area.y() + c.row;
    shapeCode = 5;      // blinking bar
    return true;
}

// -----------------------------------------------------------------------------

void TuiTerminalView::wheelEvent(TuiMouseEvent* event)
{
    // wheelDelta > 0 = scroll up (into history); < 0 = down (toward live).
    if (event->wheelDelta() != 0)
        scrollBy(event->wheelDelta() > 0 ? 3 : -3);
    event->setAccepted(true);
}

void TuiTerminalView::scrollBy(int rows)
{
    const int target = qBound(0, m_scrollOff + rows, m_parser.scrollbackSize());
    if (target == m_scrollOff)
        return;
    m_scrollOff = target;
    scheduleRender();
}

// -----------------------------------------------------------------------------

bool TuiTerminalView::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;

    // Local scrollback navigation: Shift-PgUp/Dn. (On a real terminal these
    // usually scroll the HOST's own scrollback and never reach the app — the
    // mouse wheel is the reliable path — but pass them through when delivered.)
    if ((key == tui::PageUp || key == tui::PageDown) && (e.modifiers & tui::Shift)) {
        scrollBy((key == tui::PageUp ? 1 : -1) * qMax(1, contentRect().height()));
        return true;
    }

    const QByteArray bytes = keyToBytes(e);
    if (!bytes.isEmpty()) {
        emit inputReceived(bytes);
        // Any input the device will echo lands at the live line: snap back.
        if (m_scrollOff != 0) {
            m_scrollOff = 0;
            scheduleRender();
        }
    }
    // Own every key so the Screen's directional-focus nav never steals the
    // arrows / Home / End a shell needs. App-level quits (Ctrl-D) still fire via
    // the Screen's onKeyPressed, which is emitted independently of this return.
    return true;
}

QByteArray TuiTerminalView::keyToBytes(const tui::KeyEvent& e) const
{
    const int key = e.key;
    const int mod = e.modifiers;
    QByteArray out;

    // Alt with a key that has a byte of its own is ESC and that byte. (The keys
    // below that are a sequence have the modifier in it.)
    const QByteArray alt = (mod & tui::Alt) ? "\x1b" : "";

    // Ctrl-letter range: the key code IS the control byte (0x03 = Ctrl-C, ...),
    // and Ctrl+Space is NUL.
    if (key < 0x20 && (mod & tui::Ctrl))
        return alt + char(key);

    // xterm encodes a held modifier as a second param: 1 + shift + 2*alt + 4*ctrl
    // (>= 2 when held). A key with a letter has a first one only then, one with a `~`
    // is known by it.
    const int held = 1 + ((mod & tui::Shift) ? 1 : 0) + ((mod & tui::Alt) ? 2 : 0)
                       + ((mod & tui::Ctrl) ? 4 : 0);
    auto csi = [&](char finalByte) {
        out = held > 1 ? "\x1b[1;" + QByteArray::number(held) : QByteArray("\x1b[");
        out.append(finalByte);
    };
    auto numbered = [&](int number) {
        out = "\x1b[" + QByteArray::number(number);
        if (held > 1)
            out += ';' + QByteArray::number(held);
        out.append('~');
    };

    switch (key) {
    case tui::Tab:       return "\t";
    case tui::Backspace: return alt + '\x7f';   // DEL
    case tui::Enter:     return alt + m_newline.toUtf8();
    case tui::Escape:    return "\x1b";
    case tui::Up:    csi('A'); return out;
    case tui::Down:  csi('B'); return out;
    case tui::Right: csi('C'); return out;
    case tui::Left:  csi('D'); return out;
    case tui::Home:  csi('H'); return out;
    case tui::End:   csi('F'); return out;
    case tui::Insert:   numbered(2); return out;
    case tui::Delete:   numbered(3); return out;
    case tui::PageUp:   numbered(5); return out;
    case tui::PageDown: numbered(6); return out;
    case tui::F1:  numbered(11); return out;
    case tui::F2:  numbered(12); return out;
    case tui::F3:  numbered(13); return out;
    case tui::F4:  numbered(14); return out;
    case tui::F5:  numbered(15); return out;
    case tui::F6:  numbered(17); return out;
    case tui::F7:  numbered(18); return out;
    case tui::F8:  numbered(19); return out;
    case tui::F9:  numbered(20); return out;
    case tui::F10: numbered(21); return out;
    case tui::F11: numbered(23); return out;
    case tui::F12: numbered(24); return out;
    default: break;
    }

    // Printable (ASCII or a UTF-8 codepoint). Named keys reach here with empty
    // text; real printables — and UTF-8 — carry their bytes in `text`.
    if (tui::isCharacter(key) && !e.text.isEmpty())
        return alt + e.text.toUtf8();

    return out;   // empty: unmapped, dropped
}

// -----------------------------------------------------------------------------

// What a script hands over as bytes, or as text for them.
static std::optional<QByteArray> bytesOf(const QJSValue& value)
{
    if (value.isString())
        return value.toString().toUtf8();
    // An ArrayBuffer, or a typed array on a part of one.
    const QVariant whole = value.toVariant();
    if (whole.typeId() == QMetaType::QByteArray)
        return whole.toByteArray();
    const QJSValue length = value.property(QStringLiteral("byteLength"));
    const QVariant buffer = value.property(QStringLiteral("buffer")).toVariant();
    if (!length.isNumber() || buffer.typeId() != QMetaType::QByteArray)
        return std::nullopt;
    return buffer.toByteArray().mid(value.property(QStringLiteral("byteOffset")).toInt(),
                                    length.toInt());
}

// -----------------------------------------------------------------------------

void TuiTerminalView::write(const QJSValue& data)
{
    const std::optional<QByteArray> bytes = bytesOf(data);
    if (!bytes) {
        qWarning("Tui.Terminal: write() takes a string, an ArrayBuffer or a typed array");
        return;
    }
    if (bytes->isEmpty())
        return;
    // A caller may feed bytes before the first paint: they land in a grid of the
    // right size if there was a layout.
    fitParser();
    const quint64 before = m_parser.pushedRows();
    m_parser.feed(*bytes);
    // Who looks at the history goes on seeing the same lines.
    if (m_scrollOff > 0)
        m_scrollOff = int(qMin(quint64(m_parser.scrollbackSize()),
                               m_scrollOff + (m_parser.pushedRows() - before)));
    scheduleRender();
}

QString TuiTerminalView::rowText(int row, int scrollOff) const
{
    const int h = qMax(1, contentRect().height());
    QString s;
    s.reserve(m_parser.cols());
    for (int c = 0; c < m_parser.cols(); ++c) {
        const uint32_t ch = m_parser.cellAtViewport(c, row, scrollOff, h).ch;
        if (ch == tui::kWideContinuation)
            continue;                       // right half of a wide char
        s.append(QChar::fromUcs4(ch));      // handles surrogate pairs
    }
    while (s.endsWith(QLatin1Char(' ')))
        s.chop(1);
    return s;
}

QVariantMap TuiTerminalView::cellAt(int col, int row) const
{
    QVariantMap m;
    const tui::Cell c = m_parser.cellAt(col, row);
    m.insert(QStringLiteral("ch"), static_cast<int>(c.ch));
    m.insert(QStringLiteral("fg"), c.fg == tui::ColorDefault ? -1
                                                            : static_cast<int>(c.fg & 0xFFFFFF));
    m.insert(QStringLiteral("bg"), c.bg == tui::ColorDefault ? -1
                                                            : static_cast<int>(c.bg & 0xFFFFFF));
    m.insert(QStringLiteral("attrs"), static_cast<int>(c.attrs));
    return m;
}
