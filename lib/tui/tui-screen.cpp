#include "tui-screen.h"

// -----------------------------------------------------------------------------

TuiScreen::TuiScreen(QObject* parent)
    : TuiScreenBase(TuiTerminalConfig::Fullscreen, parent) {}

// -----------------------------------------------------------------------------

void TuiScreen::componentComplete()
{
    initTerminal(/*altScreen=*/true);
    if (!m_initDone)
        return;  // initTerminal failed

    doRender();
    grantInitialFocus();
}

// doRender() lives in TuiScreenBase now (shared by both placements).
