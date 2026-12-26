#include "textedit.h"
#include "text-cursor.h"

#include "tui/render/unicode-width.h"
#include "tui/input/key.h"

// -----------------------------------------------------------------------------

static int cellWidth(const QString& s)
{
    int w = 0;
    for (uint32_t cp : tui::ucs4FromQString(s)) {
        int cw = tui::charWidth(cp);
        if (cw > 0)
            w += cw;
    }
    return w;
}

// -----------------------------------------------------------------------------

// C++ default appearance for the Model-B delegate path.
class TuiTextEditAppearance : public TuiItem {
public:
    explicit TuiTextEditAppearance(TuiTextEdit* host)
        : TuiItem(host), m_host(host) {
        YGNodeSetMeasureFunc(yogaNode(), measure);
    }

    static YGSize measure(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                           float availH, YGMeasureMode hMode) {
        auto* a = static_cast<TuiTextEditAppearance*>(YGNodeGetContext(node));
        if (!a || !a->m_host) return {0, 0};
        float maxW = 0;
        for (const QString& line : a->m_host->lines()) {
            float w = cellWidth(line);
            if (w > maxW) maxW = w;
        }
        return tui::scrollMeasureSize(maxW, float(a->m_host->lineCount()),
                                      a->m_host->scrollFillWidth(),
                                      a->m_host->scrollFillHeight(),
                                      {availW, wMode, availH, hMode});
    }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override {
        if (!isVisible() || !m_host || width() <= 0 || height() <= 0) return;

        int h = height();
        int scrollOffset = m_host->scrollOffset();
        const QStringList& lines = m_host->lines();

        tui::Style s = themed(tui::Role::Base, m_host->fg(), m_host->bg());
        auto* p = beginPaint(buf);
        p->fill(' ', s.fg, s.bg);  // blank the viewport
        for (int r = 0; r < h; ++r) {
            int lineIdx = scrollOffset + r;
            if (lineIdx < lines.size())
                p->text(0, r, lines[lineIdx], s.fg, s.bg, s.attrs);
        }

        // Synthetic cursor cell — OR-merge attrs via the painter.
        if (m_host->hasActiveFocus() && !m_host->hardwareCursorActive()) {
            int visRow = m_host->cursorRow() - scrollOffset;
            if (visRow >= 0 && visRow < h) {
                int col = cellWidth(lines[m_host->cursorRow()].left(m_host->cursorCol()));
                if (col >= 0 && col < width())
                    p->modifyAttrs(col, visRow, m_host->overwriteMode() ? tui::AttrReverse : tui::AttrUnderline);
            }
        }
    }

    TuiTextEdit* m_host;
};

// -----------------------------------------------------------------------------
// Fast-path (inline) measure + paint

static YGSize textEditMeasureFunc(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                                  float availH, YGMeasureMode hMode)
{
    auto* te = static_cast<TuiTextEdit*>(YGNodeGetContext(node));
    if (!te)
        return {0, 0};
    float maxW = 0;
    for (const QString& line : te->lines()) {
        float w = cellWidth(line);
        if (w > maxW)
            maxW = w;
    }
    // Defer a flex-filled axis to Yoga (scrollMeasureSize reports 0 there) so
    // the editor can share the bounded axis with siblings; clamp the other axis
    // so it fits its viewport instead of overflowing.
    return tui::scrollMeasureSize(maxW, float(te->lineCount()),
                                  te->scrollFillWidth(), te->scrollFillHeight(),
                                  {availW, wMode, availH, hMode});
}

// -----------------------------------------------------------------------------

TuiTextEdit::TuiTextEdit(QObject* parent)
    : TuiItem(parent)
{
    YGNodeSetMeasureFunc(yogaNode(), textEditMeasureFunc);
}

// -----------------------------------------------------------------------------

QString TuiTextEdit::text() const
{
    return m_lines.join(QLatin1Char('\n'));
}

// -----------------------------------------------------------------------------

void TuiTextEdit::setText(const QString& v)
{
    QStringList newLines = v.split(QLatin1Char('\n'));
    if (newLines.isEmpty())
        newLines.append(QString());
    if (m_lines == newLines)
        return;
    int oldCount = m_lines.size();
    m_lines = newLines;
    if (m_cursorRow >= m_lines.size())
        m_cursorRow = m_lines.size() - 1;
    if (m_cursorCol > m_lines[m_cursorRow].size())
        m_cursorCol = m_lines[m_cursorRow].size();
    ensureCursorVisible();
    emit textChanged();
    if (m_lines.size() != oldCount)
        emit lineCountChanged();
    emitCursorChanged();
    if (m_appearance) {
        markAppearanceDirty();
    } else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
}

// -----------------------------------------------------------------------------

int TuiTextEdit::lineCount() const
{
    return m_lines.size();
}

// -----------------------------------------------------------------------------

int TuiTextEdit::cursorRow() const
{
    return m_cursorRow;
}

// -----------------------------------------------------------------------------

int TuiTextEdit::cursorCol() const
{
    return m_cursorCol;
}

// -----------------------------------------------------------------------------

bool TuiTextEdit::readOnly() const
{
    return m_readOnly;
}

// -----------------------------------------------------------------------------

void TuiTextEdit::setReadOnly(bool v)
{
    if (m_readOnly == v)
        return;
    m_readOnly = v;
    emit readOnlyChanged();
}

// -----------------------------------------------------------------------------

bool TuiTextEdit::overwriteMode() const
{
    return m_overwriteMode;
}

// -----------------------------------------------------------------------------

void TuiTextEdit::setOverwriteMode(bool v)
{
    if (m_overwriteMode == v)
        return;
    m_overwriteMode = v;
    emit overwriteModeChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiTextEdit::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiTextEdit::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiTextEdit::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiTextEdit::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

QStringList TuiTextEdit::lines() const
{
    return m_lines;
}

// -----------------------------------------------------------------------------

bool TuiTextEdit::acceptsTab() const
{
    return true;
}

// -----------------------------------------------------------------------------

TuiItem* TuiTextEdit::createDefaultAppearance()
{
    return new TuiTextEditAppearance(this);
}

// -----------------------------------------------------------------------------

void TuiTextEdit::mousePressEvent(TuiMouseEvent* ev)
{
    int relRow = ev->y() - y();
    int lineIdx = m_scrollOffset + relRow;
    if (relRow < 0 || lineIdx < 0 || lineIdx >= m_lines.size()) {
        ev->setAccepted(true);
        return;
    }
    m_cursorRow = lineIdx;

    // Map the clicked cell to a UTF-16 index, honoring wide chars (matches
    // the cellWidth-based cursor placement in paint()).
    int baseX = m_appearance ? m_appearance->x() : x();
    int targetCol = qMax(0, ev->x() - baseX);
    const QString& line = m_lines[m_cursorRow];
    int w = 0, idx = 0;
    while (idx < line.size()) {
        QChar ch = line[idx];
        uint32_t cp = ch.unicode();
        int adv = 1;
        if (ch.isHighSurrogate() && idx + 1 < line.size()
            && line[idx + 1].isLowSurrogate()) {
            cp = QChar::surrogateToUcs4(ch, line[idx + 1]);
            adv = 2;
        }
        int cw = tui::charWidth(cp);
        if (cw < 0)
            cw = 0;
        if (w + cw > targetCol)
            break;
        w += cw;
        idx += adv;
    }
    m_cursorCol = idx;

    ensureCursorVisible();
    emitCursorChanged();
    scheduleRender();
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

void TuiTextEdit::wheelEvent(TuiMouseEvent* ev)
{
    // No independent scroll offset — move the cursor, which scrolls the
    // viewport via ensureCursorVisible().
    int delta = (ev->wheelDelta() > 0) ? -3 : 3;
    m_cursorRow = qBound(0, m_cursorRow + delta, m_lines.size() - 1);
    m_cursorCol = qMin(m_cursorCol, m_lines[m_cursorRow].size());
    ensureCursorVisible();
    emitCursorChanged();
    scheduleRender();
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

bool TuiTextEdit::cursorInfo(int& col, int& row, int& shapeCode) const
{
    if (!isVisible() || width() <= 0 || height() <= 0 || !hasActiveFocus())
        return false;
    int baseX = m_appearance ? m_appearance->x() : x();
    int baseW = m_appearance ? m_appearance->width() : width();
    int baseY = m_appearance ? m_appearance->y() : y();
    int visRow = m_cursorRow - m_scrollOffset;
    int h = m_appearance ? m_appearance->height() : height();
    if (visRow < 0 || visRow >= h)
        return false;
    int cursorScreenCol = baseX + cellWidth(m_lines[m_cursorRow].left(m_cursorCol));
    if (cursorScreenCol < baseX || cursorScreenCol >= baseX + baseW)
        return false;
    col = cursorScreenCol;
    row = baseY + visRow;
    shapeCode = m_overwriteMode ? 1 : 5;  // blinking block / blinking bar
    return true;
}

// -----------------------------------------------------------------------------

void TuiTextEdit::ensureCursorVisible()
{
    int h = m_appearance ? m_appearance->height() : height();
    if (h <= 0)
        return;
    if (m_cursorRow < m_scrollOffset)
        m_scrollOffset = m_cursorRow;
    else if (m_cursorRow >= m_scrollOffset + h)
        m_scrollOffset = m_cursorRow - h + 1;
}

// -----------------------------------------------------------------------------

void TuiTextEdit::emitCursorChanged()
{
    emit cursorRowChanged();
    emit cursorColChanged();
}

// -----------------------------------------------------------------------------

void TuiTextEdit::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (m_appearance)
        return;
    if (!isVisible() || width() <= 0 || height() <= 0)
        return;

    int h = height();

    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    auto* p = beginPaint(buf);
    p->fill(' ', s.fg, s.bg);  // blank the viewport
    for (int r = 0; r < h; ++r) {
        int lineIdx = m_scrollOffset + r;
        if (lineIdx < m_lines.size())
            p->text(0, r, m_lines[lineIdx], s.fg, s.bg, s.attrs);
    }

    // Synthetic cursor cell — OR-merge attrs via the painter.
    if (hasActiveFocus() && !hardwareCursorActive()) {
        int visRow = m_cursorRow - m_scrollOffset;
        if (visRow >= 0 && visRow < h) {
            int col = cellWidth(m_lines[m_cursorRow].left(m_cursorCol));
            if (col >= 0 && col < width())
                p->modifyAttrs(col, visRow, m_overwriteMode ? tui::AttrReverse : tui::AttrUnderline);
        }
    }
}

// -----------------------------------------------------------------------------

bool TuiTextEdit::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    const QString& text = e.text;
    // Navigation keys work in both normal and readOnly mode.  They are owned
    // by the widget even at a boundary (no directional-focus escape).
    switch (key) {
    case tui::Up:
        if (m_cursorRow > 0) {
            m_cursorRow--;
            m_cursorCol = qMin(m_cursorCol, m_lines[m_cursorRow].size());
            ensureCursorVisible();
            emitCursorChanged();
            scheduleRender();
        }
        return true;
    case tui::Down:
        if (m_cursorRow < m_lines.size() - 1) {
            m_cursorRow++;
            m_cursorCol = qMin(m_cursorCol, m_lines[m_cursorRow].size());
            ensureCursorVisible();
            emitCursorChanged();
            scheduleRender();
        }
        return true;
    case tui::Left:
        if (m_cursorCol > 0) {
            m_cursorCol = tui::positionBefore(m_lines[m_cursorRow], m_cursorCol);
        } else if (m_cursorRow > 0) {
            m_cursorRow--;
            m_cursorCol = m_lines[m_cursorRow].size();
        }
        ensureCursorVisible();
        emitCursorChanged();
        scheduleRender();
        return true;
    case tui::Right:
        if (m_cursorCol < m_lines[m_cursorRow].size()) {
            m_cursorCol = tui::positionAfter(m_lines[m_cursorRow], m_cursorCol);
        } else if (m_cursorRow < m_lines.size() - 1) {
            m_cursorRow++;
            m_cursorCol = 0;
        }
        ensureCursorVisible();
        emitCursorChanged();
        scheduleRender();
        return true;
    case tui::Home:
        m_cursorCol = 0;
        emitCursorChanged();
        scheduleRender();
        return true;
    case tui::End:
        m_cursorCol = m_lines[m_cursorRow].size();
        emitCursorChanged();
        scheduleRender();
        return true;
    case tui::PageUp:
        m_cursorRow = qMax(0, m_cursorRow - qMax(1, height()));
        m_cursorCol = qMin(m_cursorCol, m_lines[m_cursorRow].size());
        ensureCursorVisible();
        emitCursorChanged();
        scheduleRender();
        return true;
    case tui::PageDown:
        m_cursorRow = qMin(m_lines.size() - 1, m_cursorRow + qMax(1, height()));
        m_cursorCol = qMin(m_cursorCol, m_lines[m_cursorRow].size());
        ensureCursorVisible();
        emitCursorChanged();
        scheduleRender();
        return true;
    default:
        break;
    }

    if (m_readOnly)
        return TuiItem::keyEvent(e);

    // Toggle insert/overwrite mode.
    if (key == tui::Insert) {
        setOverwriteMode(!m_overwriteMode);
        return true;
    }

    // Tab inserts 4 spaces.
    if (key == tui::Tab) {
        m_lines[m_cursorRow].insert(m_cursorCol, QStringLiteral("    "));
        m_cursorCol += 4;
        emit textChanged();
        ensureCursorVisible();
        emitCursorChanged();
        if (m_appearance) {
            markAppearanceDirty();
        } else {
            YGNodeMarkDirty(yogaNode());
            scheduleLayout();
        }
        return true;
    }

    // Printable character input (0x20+ excludes control bytes 0x01–0x1F).
    if (tui::isCharacter(key) && !text.isEmpty()) {
        // Overwrite mode replaces chars under the cursor within the current
        // line (up to its end) instead of shifting them right.
        int overwritten = m_overwriteMode
            ? qMin(text.length(), m_lines[m_cursorRow].size() - m_cursorCol) : 0;
        m_lines[m_cursorRow].replace(m_cursorCol, overwritten, text);
        m_cursorCol += text.length();
        emit textChanged();
        ensureCursorVisible();
        emitCursorChanged();
        if (m_appearance) {
            markAppearanceDirty();
        } else {
            YGNodeMarkDirty(yogaNode());
            scheduleLayout();
        }
        return true;
    }

    switch (key) {
    case tui::Enter: {
        QString tail = m_lines[m_cursorRow].mid(m_cursorCol);
        m_lines[m_cursorRow].truncate(m_cursorCol);
        m_lines.insert(m_cursorRow + 1, tail);
        m_cursorRow++;
        m_cursorCol = 0;
        emit textChanged();
        emit lineCountChanged();
        ensureCursorVisible();
        emitCursorChanged();
        if (m_appearance) {
            markAppearanceDirty();
        } else {
            YGNodeMarkDirty(yogaNode());
            scheduleLayout();
        }
        return true;
    }
    case tui::Backspace:
        if (m_cursorCol > 0) {
            const int p = tui::positionBefore(m_lines[m_cursorRow], m_cursorCol);
            m_lines[m_cursorRow].remove(p, m_cursorCol - p);
            m_cursorCol = p;
            emit textChanged();
            ensureCursorVisible();
            emitCursorChanged();
            if (m_appearance) {
                markAppearanceDirty();
            } else {
                YGNodeMarkDirty(yogaNode());
                scheduleLayout();
            }
        } else if (m_cursorRow > 0) {
            m_cursorCol = m_lines[m_cursorRow - 1].size();
            m_lines[m_cursorRow - 1] += m_lines[m_cursorRow];
            m_lines.removeAt(m_cursorRow);
            m_cursorRow--;
            emit textChanged();
            emit lineCountChanged();
            ensureCursorVisible();
            emitCursorChanged();
            if (m_appearance) {
                markAppearanceDirty();
            } else {
                YGNodeMarkDirty(yogaNode());
                scheduleLayout();
            }
        }
        return true;
    case tui::Delete:
        if (m_cursorCol < m_lines[m_cursorRow].size()) {
            const int p = tui::positionAfter(m_lines[m_cursorRow], m_cursorCol);
            m_lines[m_cursorRow].remove(m_cursorCol, p - m_cursorCol);
            emit textChanged();
            if (m_appearance) {
                markAppearanceDirty();
            } else {
                YGNodeMarkDirty(yogaNode());
                scheduleLayout();
            }
        } else if (m_cursorRow < m_lines.size() - 1) {
            m_lines[m_cursorRow] += m_lines[m_cursorRow + 1];
            m_lines.removeAt(m_cursorRow + 1);
            emit textChanged();
            emit lineCountChanged();
            if (m_appearance) {
                markAppearanceDirty();
            } else {
                YGNodeMarkDirty(yogaNode());
                scheduleLayout();
            }
        }
        return true;
    default:
        break;
    }

    return TuiItem::keyEvent(e);
}
