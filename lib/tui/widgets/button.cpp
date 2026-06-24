#include "button.h"

#include "tui/render/cell-buffer.h"
#include "tui/render/unicode-width.h"
#include "tui/input/key.h"
#include "tui/tui-glyphs.h"

// -----------------------------------------------------------------------------

// C++ default appearance for the Model-B delegate path: an internal leaf that
// draws the "[ text ]" button look and self-sizes, reading its HOST TuiButton's
// state.  A skin's QML Component replaces this.  No Q_OBJECT: it adds no new
// meta (just virtual overrides + a measure func), so it inherits TuiItem's
// metaobject and needs no moc.
class TuiButtonAppearance : public TuiItem {
public:
    explicit TuiButtonAppearance(TuiButton* host)
        : TuiItem(host), m_host(host) {
        YGNodeSetMeasureFunc(yogaNode(), measure);
    }

    static YGSize measure(YGNodeConstRef node, float, YGMeasureMode,
                          float, YGMeasureMode) {
        auto* a = static_cast<TuiButtonAppearance*>(YGNodeGetContext(node));
        if (!a || !a->m_host) return {4, 1};
        float w = 4;  // "[ " + " ]"
        for (uint32_t cp : tui::ucs4FromQString(a->m_host->text())) {
            int cw = tui::charWidth(cp);
            if (cw > 0) w += cw;
        }
        return {w, 1.0f};
    }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override {
        if (!isVisible() || !m_host) return;
        tui::Style s = themed(tui::Role::Base, m_host->fg(), m_host->bg());
        if (m_host->hasActiveFocus()) s = focusStyle(s);

        QString preset = glyphPreset(tui::Glyph::Button);
        bool uni = unicodeGlyphs();
        QString open  = tui::buttonOpen(preset, uni) + QLatin1Char(' ');
        QString close = QLatin1Char(' ') + tui::buttonClose(preset, uni);

        auto* p = beginPaint(buf);
        p->text(0, 0, open, s.fg, s.bg, s.attrs);
        int col = 2;
        for (uint32_t cp : tui::ucs4FromQString(m_host->text())) {
            int cw = tui::charWidth(cp);
            if (cw > 0) col += cw;
        }
        p->text(2, 0, m_host->text(), s.fg, s.bg, s.attrs);
        p->text(col, 0, close, s.fg, s.bg, s.attrs);
    }

    TuiButton* m_host;
};

// -----------------------------------------------------------------------------
// Fast-path (inline) measure + paint, identical to the pre-skin era

static YGSize buttonMeasureFunc(YGNodeConstRef node, float, YGMeasureMode,
                                float, YGMeasureMode)
{
    auto* btn = static_cast<TuiButton*>(YGNodeGetContext(node));
    if (!btn || btn->text().isEmpty())
        return {4, 1};

    float w = 4; // "[ " + " ]"
    for (uint32_t cp : tui::ucs4FromQString(btn->text())) {
        int cw = tui::charWidth(cp);
        if (cw > 0)
            w += cw;
    }
    return {w, 1.0f};
}

// -----------------------------------------------------------------------------

TuiButton::TuiButton(QObject* parent)
    : TuiItem(parent)
{
    YGNodeSetMeasureFunc(yogaNode(), buttonMeasureFunc);
}

// -----------------------------------------------------------------------------

QString TuiButton::text() const
{
    return m_text;
}

// -----------------------------------------------------------------------------

void TuiButton::setText(const QString& v)
{
    if (m_text == v)
        return;
    m_text = v;
    if (m_appearance) {
        markAppearanceDirty();
    } else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
    emit textChanged();
}

// -----------------------------------------------------------------------------

int TuiButton::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiButton::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiButton::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiButton::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

TuiItem* TuiButton::createDefaultAppearance()
{
    return new TuiButtonAppearance(this);
}

// -----------------------------------------------------------------------------

void TuiButton::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    // Delegate path: the internal appearance child handles paint.
    if (m_appearance)
        return;
    // Fast path: inline paint, identical to the pre-skin era.
    if (!isVisible() || m_text.isEmpty())
        return;

    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    if (hasActiveFocus())
        s = focusStyle(s);

    QString preset = glyphPreset(tui::Glyph::Button);
    bool uni = unicodeGlyphs();
    QString open  = tui::buttonOpen(preset, uni) + QLatin1Char(' ');
    QString close = QLatin1Char(' ') + tui::buttonClose(preset, uni);

    auto* p = beginPaint(buf);
    p->text(0, 0, open, s.fg, s.bg, s.attrs);
    int col = 2;
    for (uint32_t cp : tui::ucs4FromQString(m_text)) {
        int cw = tui::charWidth(cp);
        if (cw > 0)
            col += cw;
    }
    p->text(2, 0, m_text, s.fg, s.bg, s.attrs);
    p->text(col, 0, close, s.fg, s.bg, s.attrs);
}

// -----------------------------------------------------------------------------

bool TuiButton::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    if (key == tui::Enter || key == 0x20) {
        emit clicked();
        return true;
    }
    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiButton::mousePressEvent(TuiMouseEvent* ev)
{
    emit clicked();
    ev->setAccepted(true);
}
