#include "input.h"
#include "text-cursor.h"

#include "tui/render/unicode-width.h"
#include "tui/input/key.h"

// -----------------------------------------------------------------------------

// C++ default appearance for the Model-B delegate path: an internal leaf that
// draws the input field (background, text, placeholder, synthetic cursor),
// reading its HOST TuiInput's state.  Fills the host's space via flexGrow.
class TuiInputAppearance : public TuiItem {
public:
    explicit TuiInputAppearance(TuiInput* host)
        : TuiItem(host), m_host(host) {
        YGNodeStyleSetFlexGrow(yogaNode(), 1.0f);
    }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override {
        if (!isVisible() || !m_host || width() <= 0) return;

        tui::Style s = themed(tui::Role::Base, m_host->fg(), m_host->bg());
        auto* p = beginPaint(buf);
        p->fill(' ', s.fg, s.bg);  // background

        if (m_host->text().isEmpty() && !m_host->placeholderText().isEmpty()) {
            tui::Style mu = mutedStyle(s);
            p->text(0, 0, m_host->placeholderText(), mu.fg, mu.bg, uint8_t(mu.attrs));
        } else {
            p->text(0, 0, m_host->text().mid(m_host->scrollOffset()), s.fg, s.bg, s.attrs);
        }

        // Synthetic cursor cell — OR-merge attrs via the painter.
        if (m_host->hasActiveFocus() && !m_host->hardwareCursorActive()) {
            int col = m_host->cursorPosition() - m_host->scrollOffset();
            if (col >= 0 && col < width())
                p->modifyAttrs(col, 0, m_host->overwriteMode() ? tui::AttrReverse : tui::AttrUnderline);
        }
    }

    TuiInput* m_host;
};

// -----------------------------------------------------------------------------
// Fast-path (inline) paint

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
    if (m_cursorPos > m_text.length())
        setCursorPosition(m_text.length());
    emit textChanged();
    scheduleRender();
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
    v = qBound(0, v, m_text.length());
    if (m_cursorPos == v)
        return;
    m_cursorPos = v;
    ensureCursorVisible();
    emit cursorPositionChanged();
    scheduleRender();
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

TuiItem* TuiInput::createDefaultAppearance()
{
    return new TuiInputAppearance(this);
}

// -----------------------------------------------------------------------------

void TuiInput::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (m_appearance)
        return;   // delegate path: appearance handles paint
    if (!isVisible() || width() <= 0)
        return;

    // Fast path: inline paint, identical to the pre-skin era.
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
    // driving this widget (see hardwareCursorActive / cursorInfo).  OR-merges
    // Reverse (overwrite) or Underline (insert) into the cell's attrs.
    if (hasActiveFocus() && !hardwareCursorActive()) {
        int col = m_cursorPos - m_scrollOffset;
        if (col >= 0 && col < width())
            p->modifyAttrs(col, 0, m_overwriteMode ? tui::AttrReverse : tui::AttrUnderline);
    }
}

// -----------------------------------------------------------------------------

void TuiInput::deleteWordBefore()
{
    int p = m_cursorPos;
    while (p > 0 && m_text.at(p - 1).isSpace()) --p;
    while (p > 0 && !m_text.at(p - 1).isSpace()) --p;
    if (p == m_cursorPos)
        return;
    m_text.remove(p, m_cursorPos - p);
    m_cursorPos = p;
    emit textChanged();
    ensureCursorVisible();
    emit cursorPositionChanged();
    scheduleRender();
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
            if (m_cursorPos > 0) {
                m_text.remove(0, m_cursorPos);
                m_cursorPos = 0;
                emit textChanged();
                ensureCursorVisible();
                emit cursorPositionChanged();
                scheduleRender();
            }
            return true;
        case 0x0B: // Ctrl-K → kill to end of line
            if (m_cursorPos < m_text.length()) {
                m_text.truncate(m_cursorPos);
                emit textChanged();
                scheduleRender();
            }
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
        if (modifiers & tui::Alt) {
            deleteWordBefore();
        } else if (m_cursorPos > 0) {
            const int p = tui::positionBefore(m_text, m_cursorPos);
            m_text.remove(p, m_cursorPos - p);
            m_cursorPos = p;
            emit textChanged();
            ensureCursorVisible();
            emit cursorPositionChanged();
            scheduleRender();
        }
        return true;
    case tui::Delete:
        if (m_cursorPos < m_text.length()) {
            m_text.remove(m_cursorPos, tui::positionAfter(m_text, m_cursorPos) - m_cursorPos);
            emit textChanged();
            scheduleRender();
        }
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
    // Map the clicked cell to a character index (1 cell per char, matching
    // paint()).  setCursorPosition clamps to [0, text length].
    int offset = m_scrollOffset + (ev->x() - (m_appearance ? m_appearance->x() : x()));
    setCursorPosition(offset);
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

bool TuiInput::cursorInfo(int& col, int& row, int& shapeCode) const
{
    if (!isVisible() || width() <= 0 || !hasActiveFocus())
        return false;
    int baseX = m_appearance ? m_appearance->x() : x();
    int baseW = m_appearance ? m_appearance->width() : width();
    int baseY = m_appearance ? m_appearance->y() : y();
    int cursorCol = baseX + (m_cursorPos - m_scrollOffset);
    if (cursorCol < baseX || cursorCol >= baseX + baseW)
        return false;
    col = cursorCol;
    row = baseY;
    shapeCode = m_overwriteMode ? 1 : 5;  // blinking block / blinking bar
    return true;
}

// -----------------------------------------------------------------------------

void TuiInput::ensureCursorVisible()
{
    int visibleCols = m_appearance ? m_appearance->width() : width();
    if (visibleCols <= 0)
        return;

    if (m_cursorPos < m_scrollOffset) {
        m_scrollOffset = m_cursorPos;
    } else if (m_cursorPos - m_scrollOffset >= visibleCols) {
        m_scrollOffset = m_cursorPos - visibleCols + 1;
    }
}
