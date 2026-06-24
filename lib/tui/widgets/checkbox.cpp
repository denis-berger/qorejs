#include "checkbox.h"

#include "tui/render/cell-buffer.h"
#include "tui/render/unicode-width.h"
#include "tui/input/key.h"
#include "tui/tui-glyphs.h"

// -----------------------------------------------------------------------------

// C++ default appearance for the Model-B delegate path.
class TuiCheckboxAppearance : public TuiItem {
public:
    explicit TuiCheckboxAppearance(TuiCheckbox* host)
        : TuiItem(host), m_host(host) {
        YGNodeSetMeasureFunc(yogaNode(), measure);
    }

    static YGSize measure(YGNodeConstRef node, float, YGMeasureMode,
                          float, YGMeasureMode) {
        auto* a = static_cast<TuiCheckboxAppearance*>(YGNodeGetContext(node));
        if (!a || !a->m_host) return {5, 1};
        float w = 5; // "[✓] " = 4 chars + 1 space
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

        bool uni = unicodeGlyphs();
        QString preset = glyphPreset(tui::Glyph::Toggle);
        QString indicator = (m_host->checked() ? tui::toggleOn(preset, uni)
                                               : tui::toggleOff(preset, uni))
                            + QLatin1Char(' ');
        auto* p = beginPaint(buf);
        p->text(0, 0, indicator, s.fg, s.bg, s.attrs);
        p->text(4, 0, m_host->text(), s.fg, s.bg, s.attrs);
    }

    TuiCheckbox* m_host;
};

// -----------------------------------------------------------------------------
// Fast-path (inline) measure + paint

static YGSize checkboxMeasureFunc(YGNodeConstRef node, float, YGMeasureMode,
                                  float, YGMeasureMode)
{
    auto* cb = static_cast<TuiCheckbox*>(YGNodeGetContext(node));
    if (!cb)
        return {5, 1};

    float w = 5; // "[✓] " = 4 chars + 1 space
    for (uint32_t cp : tui::ucs4FromQString(cb->text())) {
        int cw = tui::charWidth(cp);
        if (cw > 0)
            w += cw;
    }
    return {w, 1.0f};
}

// -----------------------------------------------------------------------------

TuiCheckbox::TuiCheckbox(QObject* parent)
    : TuiItem(parent)
{
    YGNodeSetMeasureFunc(yogaNode(), checkboxMeasureFunc);
}

// -----------------------------------------------------------------------------

QString TuiCheckbox::text() const
{
    return m_text;
}

// -----------------------------------------------------------------------------

void TuiCheckbox::setText(const QString& v)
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

bool TuiCheckbox::checked() const
{
    return m_checked;
}

// -----------------------------------------------------------------------------

void TuiCheckbox::setChecked(bool v)
{
    if (m_checked == v)
        return;
    m_checked = v;
    emit checkedChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiCheckbox::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiCheckbox::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiCheckbox::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiCheckbox::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

TuiItem* TuiCheckbox::createDefaultAppearance()
{
    return new TuiCheckboxAppearance(this);
}

// -----------------------------------------------------------------------------

void TuiCheckbox::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (m_appearance)
        return;
    if (!isVisible())
        return;

    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    if (hasActiveFocus())
        s = focusStyle(s);

    bool uni = unicodeGlyphs();
    QString preset = glyphPreset(tui::Glyph::Toggle);
    QString indicator = (m_checked ? tui::toggleOn(preset, uni)
                                   : tui::toggleOff(preset, uni)) + QLatin1Char(' ');
    auto* p = beginPaint(buf);
    p->text(0, 0, indicator, s.fg, s.bg, s.attrs);
    p->text(4, 0, m_text, s.fg, s.bg, s.attrs);
}

// -----------------------------------------------------------------------------

bool TuiCheckbox::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    if (key == tui::Enter || key == 0x20) {
        toggle();
        return true;
    }
    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiCheckbox::mousePressEvent(TuiMouseEvent* ev)
{
    toggle();
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

void TuiCheckbox::toggle()
{
    m_checked = !m_checked;
    emit checkedChanged();
    emit toggled();
    scheduleRender();
}
