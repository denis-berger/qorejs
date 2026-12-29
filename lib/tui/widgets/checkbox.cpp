#include "checkbox.h"

#include "tui/tui-glyphs.h"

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

void TuiCheckbox::drawLook(TuiPainter* p)
{
    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    if (hasActiveFocus())
        s = focusStyle(s);

    const bool unicode = unicodeGlyphs();
    const QString preset = glyphPreset(tui::Glyph::Toggle);
    p->text(0, 0, m_checked ? tui::toggleOn(preset, unicode) : tui::toggleOff(preset, unicode),
            s.fg, s.bg, s.attrs);
    p->text(3, 0, QLatin1Char(' ') + m_text, s.fg, s.bg, s.attrs);
}

// -----------------------------------------------------------------------------

void TuiCheckbox::activate()
{
    setChecked(!m_checked);
    emit toggled();
}
