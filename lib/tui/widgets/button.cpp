#include "button.h"

#include "tui/tui-glyphs.h"

// -----------------------------------------------------------------------------

void TuiButton::drawLook(TuiPainter* p)
{
    tui::Style s = themed(tui::Role::Base, m_fg, m_bg);
    if (hasActiveFocus())
        s = focusStyle(s);

    const QString preset = glyphPreset(tui::Glyph::Button);
    const bool unicode = unicodeGlyphs();
    p->text(0, 0, tui::buttonOpen(preset, unicode) + QLatin1Char(' ') + m_text + QLatin1Char(' ')
                      + tui::buttonClose(preset, unicode),
            s.fg, s.bg, s.attrs);
}
