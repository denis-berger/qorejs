#include "tui-terminal-view.h"

#include <QMetaType>
#include <QVariant>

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
    if (m_scrollOff > m_parser.scrollbackSize()) {
        m_scrollOff = 0;
        scheduleRender();
    }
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

void TuiTerminalView::paint(tui::CellBuffer& buf, tui::ColorTier /*tier*/)
{
    if (!isVisible() || width() <= 0 || height() <= 0)
        return;
    const int w = width();
    const int h = height();

    // Keep the emulator grid in lockstep with the laid-out item size. The
    // widget has no intrinsic content, so it learns its dimensions here (and in
    // cursorInfo) rather than from a Yoga measure func.
    if (m_parser.cols() != w || m_parser.rows() != h)
        m_parser.resize(w, h);

    // beginPaint marks the item's rect as painted this frame; the viewport is
    // then blitted straight into the screen back buffer at the item's absolute
    // position (the same buffer the painter wraps).
    beginPaint(buf);
    if (m_scrollOff == 0) {
        buf.blit(m_parser.screen(), 0, 0, x(), y(), w, h);
    } else {
        m_parser.blitViewport(m_view, m_scrollOff, h);
        buf.blit(m_view, 0, 0, x(), y(), w, h);
    }
}

bool TuiTerminalView::cursorInfo(int& col, int& row, int& shapeCode) const
{
    if (!isVisible() || width() <= 0 || height() <= 0 || !hasActiveFocus())
        return false;
    if (m_scrollOff > 0)
        return false;   // hide the hardware cursor while paging history
    const auto c = m_parser.cursor();
    if (!c.visible)
        return false;
    col = x() + c.col;
    row = y() + c.row;
    shapeCode = 5;      // blinking bar
    return true;
}

// -----------------------------------------------------------------------------

void TuiTerminalView::wheelEvent(TuiMouseEvent* event)
{
    // wheelDelta > 0 = scroll up (into history); < 0 = down (toward live).
    scrollBy(event->wheelDelta() > 0 ? -3 : 3);
    event->setAccepted(true);
}

void TuiTerminalView::scrollBy(int rows)
{
    if (rows == 0)
        return;
    int target = m_scrollOff + rows;
    const int maxOff = m_parser.scrollbackSize();
    if (target < 0) target = 0;
    if (target > maxOff) target = maxOff;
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
        scrollBy((key == tui::PageUp ? -1 : 1) * qMax(1, height()));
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

    // Modifier-aware CSI suffix for arrows / Home / End. xterm encodes a held
    // modifier as a second param: 1 + shift + 2*alt + 4*ctrl (>= 2 when held).
    auto csi = [&](char finalByte) {
        const int held = mod & (tui::Shift | tui::Alt | tui::Ctrl);
        if (held == 0) {
            out = "\x1b[";
            out.append(finalByte);
        } else {
            const int mc = 1 + ((mod & tui::Shift) ? 1 : 0)
                             + ((mod & tui::Alt) ? 2 : 0)
                             + ((mod & tui::Ctrl) ? 4 : 0);
            out = "\x1b[1;";
            out += QByteArray::number(mc);
            out.append(finalByte);
        }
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
    case tui::Insert:   return "\x1b[2~";
    case tui::Delete:   return "\x1b[3~";
    case tui::PageUp:   return "\x1b[5~";
    case tui::PageDown: return "\x1b[6~";
    case tui::F1:  return "\x1b[11~";
    case tui::F2:  return "\x1b[12~";
    case tui::F3:  return "\x1b[13~";
    case tui::F4:  return "\x1b[14~";
    case tui::F5:  return "\x1b[15~";
    case tui::F6:  return "\x1b[17~";
    case tui::F7:  return "\x1b[18~";
    case tui::F8:  return "\x1b[19~";
    case tui::F9:  return "\x1b[20~";
    case tui::F10: return "\x1b[21~";
    case tui::F11: return "\x1b[23~";
    case tui::F12: return "\x1b[24~";
    default: break;
    }

    // Printable (ASCII or a UTF-8 codepoint). Named keys reach here with empty
    // text; real printables — and UTF-8 — carry their bytes in `text`.
    if (tui::isCharacter(key) && !e.text.isEmpty())
        return alt + e.text.toUtf8();

    return out;   // empty: unmapped, dropped
}

// -----------------------------------------------------------------------------

void TuiTerminalView::write(const QJSValue& data)
{
    QByteArray bytes;
    if (data.isString()) {
        bytes = data.toString().toUtf8();
    } else {
        // ArrayBuffer (and anything else V4 converts to QByteArray) — same
        // dispatch as JsRttChannel::write.
        const QVariant v = data.toVariant();
        if (v.typeId() == QMetaType::QByteArray)
            bytes = v.toByteArray();
        else
            return;   // not a string nor bytes: ignore
    }
    if (bytes.isEmpty())
        return;
    // Size the parser to the laid-out item if it hasn't been yet, so a caller
    // feeding bytes before the first paint (e.g. a test reading cellAt right
    // after write) sees them land in the grid. paint() keeps it in sync after.
    if (width() > 0 && height() > 0 && (m_parser.cols() != width() || m_parser.rows() != height()))
        m_parser.resize(width(), height());
    m_parser.feed(bytes);
    scheduleRender();
}

QString TuiTerminalView::rowText(int row, int scrollOff) const
{
    const int h = qMax(1, height());
    QString s;
    s.reserve(m_parser.cols());
    for (int c = 0; c < m_parser.cols(); ++c) {
        const uint32_t ch = m_parser.cellAtViewport(c, row, scrollOff, h).ch;
        if (ch == tui::kWideContinuation)
            continue;                       // right half of a wide char
        s.append(QChar::fromUcs4(ch));      // handles surrogate pairs
    }
    return s.trimmed();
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
