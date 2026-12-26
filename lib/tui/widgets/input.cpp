#include "input.h"
#include "text-cursor.h"

#include "tui/input/key.h"

#include <QPointer>

#include <utility>

// -----------------------------------------------------------------------------

TuiInput::TuiInput(QObject* parent)
    : TuiItem(parent)
{
    YGNodeStyleSetMinWidth(yogaNode(), 3.0f);
    YGNodeStyleSetHeight(yogaNode(), 1.0f);
}

// -----------------------------------------------------------------------------

QString TuiInput::text() const
{
    return m_text;
}

// -----------------------------------------------------------------------------

void TuiInput::setText(const QString& v)
{
    if (m_text == v)
        return;
    m_text = v;
    const int pos = tui::validPosition(m_text, !isComplete() && m_wantedPos >= 0 ? m_wantedPos
                                                                                 : m_cursorPos);
    const bool moved = std::exchange(m_cursorPos, pos) != pos;
    fitView();
    scheduleRender();
    emit textChanged();
    if (moved)
        emit cursorPositionChanged();
}

// -----------------------------------------------------------------------------

QString TuiInput::placeholderText() const
{
    return m_placeholderText;
}

// -----------------------------------------------------------------------------

void TuiInput::setPlaceholderText(const QString& v)
{
    if (m_placeholderText == v)
        return;
    m_placeholderText = v;
    emit placeholderTextChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiInput::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiInput::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiInput::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiInput::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiInput::maximumLength() const
{
    return m_maximumLength;
}

// -----------------------------------------------------------------------------

void TuiInput::setMaximumLength(int v)
{
    if (m_maximumLength == v)
        return;
    m_maximumLength = v;
    emit maximumLengthChanged();
}

// -----------------------------------------------------------------------------

int TuiInput::cursorPosition() const
{
    return m_cursorPos;
}

// -----------------------------------------------------------------------------

void TuiInput::setCursorPosition(int v)
{
    if (!isComplete())
        m_wantedPos = v;
    v = tui::validPosition(m_text, v);
    if (m_cursorPos == v)
        return;
    m_cursorPos = v;
    fitView();
    scheduleRender();
    emit cursorPositionChanged();
}

// -----------------------------------------------------------------------------

bool TuiInput::overwriteMode() const
{
    return m_overwriteMode;
}

// -----------------------------------------------------------------------------

void TuiInput::setOverwriteMode(bool v)
{
    if (m_overwriteMode == v)
        return;
    m_overwriteMode = v;
    emit overwriteModeChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiInput::drawLook(TuiPainter* p)
{
    const tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    p->fill(' ', s.fg, s.bg);  // background

    if (m_text.isEmpty() && !m_placeholderText.isEmpty()) {
        // Placeholder uses the Muted role, falling back to dimmed base.
        const tui::Style muted = mutedStyle(s);
        p->text(0, 0, m_placeholderText, muted.fg, muted.bg, muted.attrs);
    } else {
        p->text(0, 0, m_text.mid(m_scrollOffset), s.fg, s.bg, s.attrs);
    }

    // Draw synthetic cursor cell — only when the real terminal cursor is not
    // driving this widget (see hardwareCursorActive / cursorInfo).  OR-merges
    // Reverse (overwrite) or Underline (insert) into the cell's attrs.
    if (hasActiveFocus() && !hardwareCursorActive())
        p->modifyAttrs(cursorCell(), 0, m_overwriteMode ? tui::AttrReverse : tui::AttrUnderline);
}

// -----------------------------------------------------------------------------

int TuiInput::cursorCell() const
{
    return tui::cellsBetween(m_text, m_scrollOffset, m_cursorPos);
}

// -----------------------------------------------------------------------------

void TuiInput::applyLayoutResults()
{
    TuiItem::applyLayoutResults();
    if (isVisible())
        fitView();
}

// -----------------------------------------------------------------------------

void TuiInput::fitView()
{
    const int width = lookRect().width();
    if (width <= 0)
        return;     // no layout yet
    // No blank cells behind the text, but the one for the cursor, while some is hidden.
    const int last = tui::positionToFit(m_text, m_text.length(), width - 1);
    const int cursor = qMin(tui::cellsAt(m_text, m_cursorPos), width);
    const int first = tui::positionToFit(m_text, m_cursorPos, width - cursor);
    m_scrollOffset = qMin(qMax(qMin(m_scrollOffset, last), first), m_cursorPos);
}

// -----------------------------------------------------------------------------

void TuiInput::edit(int from, int to, const QString& with)
{
    if (from == to && with.isEmpty())
        return;
    const int pos = from + with.length();
    const bool moved = std::exchange(m_cursorPos, pos) != pos;
    m_text.replace(from, to - from, with);
    fitView();
    scheduleRender();
    const QPointer<TuiInput> guard(this);
    emit textChanged();
    if (guard && moved)
        emit cursorPositionChanged();
}

// -----------------------------------------------------------------------------

void TuiInput::deleteWordBefore()
{
    int p = m_cursorPos;
    while (p > 0 && m_text.at(p - 1).isSpace()) --p;
    while (p > 0 && !m_text.at(p - 1).isSpace()) --p;
    edit(p, m_cursorPos);
}

// -----------------------------------------------------------------------------

bool TuiInput::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    const int modifiers = e.modifiers;
    const QString& text = e.text;
    // Printable character input.  Owned by the widget even when rejected at
    // maximumLength.  Guard out control-byte combos: the key parser delivers
    // Ctrl+<letter> as a control key code (0x01..0x1A) with a non-empty letter
    // text (e.g. Ctrl-D → key 0x04, text "D"); requiring a printable key code
    // (>= 0x20) stops those from being typed as literal characters, leaving the
    // host free to act on them (Ctrl-D = EOF, etc.).
    if (tui::isCharacter(key) && !text.isEmpty()) {
        // In overwrite mode, typed chars replace those under the cursor
        // (up to end of text) rather than shifting them right.
        const int end = m_overwriteMode ? tui::overwriteEnd(m_text, m_cursorPos, text)
                                        : m_cursorPos;
        const int length = m_text.length() - (end - m_cursorPos) + text.length();
        if (m_maximumLength <= 0 || length <= m_maximumLength)
            edit(m_cursorPos, end, text);
        return true;
    }

    // Emacs/readline editing chords (Ctrl+letter). The parser reports these as a
    // control key code (Ctrl-A = 0x01 … Ctrl-Z = 0x1A) carrying the Ctrl
    // modifier. Ctrl-D (0x04) and any chord not handled here deliberately bubble
    // to the host (e.g. the REPL treats Ctrl-D as EOF).
    if ((modifiers & tui::Ctrl) && key >= 0x01 && key <= 0x1A) {
        switch (key) {
        case 0x01: // Ctrl-A → start of line
            setCursorPosition(0);
            return true;
        case 0x05: // Ctrl-E → end of line
            setCursorPosition(m_text.length());
            return true;
        case 0x02: // Ctrl-B → back one char
            setCursorPosition(tui::positionBefore(m_text, m_cursorPos));
            return true;
        case 0x06: // Ctrl-F → forward one char
            setCursorPosition(tui::positionAfter(m_text, m_cursorPos));
            return true;
        case 0x15: // Ctrl-U → kill to start of line
            edit(0, m_cursorPos);
            return true;
        case 0x0B: // Ctrl-K → kill to end of line
            edit(m_cursorPos, m_text.length());
            return true;
        case 0x17: // Ctrl-W → delete previous word
            deleteWordBefore();
            return true;
        default:
            break;   // unhandled Ctrl chords bubble to the host
        }
    }

    switch (key) {
    case tui::Insert:
        setOverwriteMode(!m_overwriteMode);
        return true;
    case tui::Backspace:
        if (modifiers & tui::Alt)
            deleteWordBefore();
        else if (m_cursorPos > 0)
            edit(tui::positionBefore(m_text, m_cursorPos), m_cursorPos);
        return true;
    case tui::Delete:
        if (m_cursorPos < m_text.length())
            edit(m_cursorPos, tui::positionAfter(m_text, m_cursorPos));
        return true;
    case tui::Left:
        setCursorPosition(tui::positionBefore(m_text, m_cursorPos));
        return true;
    case tui::Right:
        setCursorPosition(tui::positionAfter(m_text, m_cursorPos));
        return true;
    case tui::Home:
        setCursorPosition(0);
        return true;
    case tui::End:
        setCursorPosition(m_text.length());
        return true;
    case tui::Enter:
        emit accepted();
        return true;
    case tui::Up:
        emit upPressed();
        return true;
    case tui::Down:
        emit downPressed();
        return true;
    case tui::Tab:
        // Only delivered when the host opted in via `acceptsTab` (the Screen
        // otherwise uses Tab for focus-nav). Offer it as a signal like Up/Down.
        emit tabPressed();
        return true;
    default:
        break;
    }

    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiInput::mousePressEvent(TuiMouseEvent* ev)
{
    if (!isLeftPress(ev))
        return;
    ev->setAccepted(true);
    const int cell = qMax(0, ev->x() - lookRect().x());
    setCursorPosition(tui::positionAtCell(m_text, m_scrollOffset, cell));
}

// -----------------------------------------------------------------------------

bool TuiInput::cursorInfo(int& col, int& row, int& shapeCode) const
{
    const QRect area = lookRect();
    const int cell = cursorCell();
    if (!isVisible() || !hasActiveFocus() || area.isEmpty() || cell >= area.width())
        return false;
    col = area.x() + cell;
    row = area.y();
    shapeCode = m_overwriteMode ? 1 : 5;  // blinking block / blinking bar
    return true;
}
