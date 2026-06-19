import QtQml
import Tui

Screen {
    id: root
    Spinner { id: sp }

    Component.onCompleted: {
        // Spinner exists and has correct defaults.
        if (sp.running !== true) { console.error("FAIL: running default"); exit(1) }
        if (sp.style !== Spinner.Dots) { console.error("FAIL: style default"); exit(1) }
        if (sp.interval !== 80)  { console.error("FAIL: interval default"); exit(1) }

        // Set style (named enum token; type-checked, so a bad value is a
        // load-time error rather than a silently-rejected assignment).
        sp.style = Spinner.Line;
        if (sp.style !== Spinner.Line) { console.error("FAIL: setStyle"); exit(1) }

        // Stop/start
        sp.running = false;
        if (sp.running !== false) { console.error("FAIL: stop"); exit(1) }
        sp.running = true;
        if (sp.running !== true)  { console.error("FAIL: start"); exit(1) }

        console.error("TUI_SPINNER_OK");
        exit(0);
    }

    Timer { interval: 3000; running: true; onTriggered: { console.error("FAIL: timeout"); exit(1) } }
}
