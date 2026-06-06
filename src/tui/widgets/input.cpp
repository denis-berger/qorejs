#include "input.h"

#include "tui/render/cell_buffer.h"
#include "tui/render/unicode_width.h"
#include "tui/input/key.h"


TuiInput::TuiInput(QObject* parent) : TuiItem(parent) {
    YGNodeStyleSetMinWidth(yogaNode(), 3.0f);
    YGNodeStyleSetHeight(yogaNode(), 1.0f);
}

QString TuiInput::text() const { return m_text; }
void TuiInput::setText(const QString& v) {
    if (m_text == v) return;
    m_text = v;
    if (m_cursorPos > m_text.length())
        setCursorPosition(m_text.length());
    emit textChanged();
    scheduleRender();
}

QString TuiInput::placeholderText() const { return m_placeholderText; }
void TuiInput::setPlaceholderText(const QString& v) {
    if (m_placeholderText == v) return;
    m_placeholderText = v;
    emit placeholderTextChanged();
    scheduleRender();
}

int TuiInput::fg() const { return m_fg; }
void TuiInput::setFg(int v) {
    if (m_fg == v) return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

int TuiInput::bg() const { return m_bg; }
void TuiInput::setBg(int v) {
    if (m_bg == v) return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

int TuiInput::maximumLength() const { return m_maximumLength; }
void TuiInput::setMaximumLength(int v) {
    if (m_maximumLength == v) return;
    m_maximumLength = v;
    emit maximumLengthChanged();
}

int TuiInput::cursorPosition() const { return m_cursorPos; }
void TuiInput::setCursorPosition(int v) {
    v = qBound(0, v, m_text.length());
    if (m_cursorPos == v) return;
    m_cursorPos = v;
    ensureCursorVisible();
    emit cursorPositionChanged();
    scheduleRender();
}

bool TuiInput::overwriteMode() const { return m_overwriteMode; }
void TuiInput::setOverwriteMode(bool v) {
    if (m_overwriteMode == v) return;
    m_overwriteMode = v;
    emit overwriteModeChanged();
    scheduleRender();
}

void TuiInput::paint(tui::CellBuffer& buf, tui::ColorTier) {
    if (!isVisible() || width() <= 0) return;

    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    auto* p = beginPaint(buf);
    p->fill(' ', s.fg, s.bg);  // background

    if (m_text.isEmpty() && !m_placeholderText.isEmpty()) {
        // Placeholder uses the Muted role, falling back to dimmed base.
        tui::Style mu = mutedStyle(s);
        p->text(0, 0, m_placeholderText, mu.fg, mu.bg, uint8_t(mu.attrs));
    } else {
        // Draw visible portion of text.
        p->text(0, 0, m_text.mid(m_scrollOffset), s.fg, s.bg, s.attrs);
    }

    // Draw synthetic cursor cell — only when the real terminal cursor is not
    // driving this widget (see hardwareCursorActive / cursorInfo).  This is a
    // read-modify-write (preserve the char, flip attrs) the painter can't do,
    // so it pokes the buffer at absolute coords.
    if (hasActiveFocus() && !hardwareCursorActive()) {
        int maxCol = x() + width();
        int cursorCol = x() + (m_cursorPos - m_scrollOffset);
        if (cursorCol >= x() && cursorCol < maxCol) {
            tui::Cell cursorCell = buf.cellAt(cursorCol, y());
            // Cursor aspect reflects the edit mode: a reverse-video block for
            // overwrite (it sits on the char it will replace), an underline
            // caret for insert.
            cursorCell.attrs = m_overwriteMode ? tui::AttrReverse : tui::AttrUnderline;
            buf.setCell(cursorCol, y(), cursorCell);
        }
    }
}

bool TuiInput::keyEvent(int key, const QString& text) {
    // Printable character input.  Owned by the widget even when rejected at
    // maximumLength.
    if (key < tui::Escape && !text.isEmpty()) {
        // In overwrite mode, typed chars replace those under the cursor
        // (up to end of text) rather than shifting them right.
        int overwritten = m_overwriteMode
            ? qMin(text.length(), m_text.length() - m_cursorPos) : 0;
        if (m_maximumLength > 0
            && m_text.length() - overwritten >= m_maximumLength)
            return true;
        m_text.replace(m_cursorPos, overwritten, text);
        m_cursorPos += text.length();
        emit textChanged();
        ensureCursorVisible();
        emit cursorPositionChanged();
        scheduleRender();
        return true;
    }

    switch (key) {
    case tui::Insert:
        setOverwriteMode(!m_overwriteMode);
        return true;
    case tui::Backspace:
        if (m_cursorPos > 0) {
            m_text.remove(m_cursorPos - 1, 1);
            m_cursorPos--;
            emit textChanged();
            ensureCursorVisible();
            emit cursorPositionChanged();
            scheduleRender();
        }
        return true;
    case tui::Delete:
        if (m_cursorPos < m_text.length()) {
            m_text.remove(m_cursorPos, 1);
            emit textChanged();
            scheduleRender();
        }
        return true;
    case tui::Left:
        setCursorPosition(m_cursorPos - 1);
        return true;
    case tui::Right:
        setCursorPosition(m_cursorPos + 1);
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
    default:
        break;
    }

    return TuiItem::keyEvent(key, text);
}

void TuiInput::mousePressEvent(TuiMouseEvent* ev) {
    // Map the clicked cell to a character index (1 cell per char, matching
    // paint()).  setCursorPosition clamps to [0, text length].
    setCursorPosition(m_scrollOffset + (ev->x() - x()));
    ev->setAccepted(true);
}

bool TuiInput::cursorInfo(int& col, int& row, int& shapeCode) const {
    if (!isVisible() || width() <= 0 || !hasActiveFocus()) return false;
    int cursorCol = x() + (m_cursorPos - m_scrollOffset);
    if (cursorCol < x() || cursorCol >= x() + width()) return false;
    col = cursorCol;
    row = y();
    shapeCode = m_overwriteMode ? 1 : 5;  // blinking block / blinking bar
    return true;
}

void TuiInput::ensureCursorVisible() {
    if (width() <= 0) return;

    int visibleCols = width();

    if (m_cursorPos < m_scrollOffset) {
        m_scrollOffset = m_cursorPos;
    } else if (m_cursorPos - m_scrollOffset >= visibleCols) {
        m_scrollOffset = m_cursorPos - visibleCols + 1;
    }
}
