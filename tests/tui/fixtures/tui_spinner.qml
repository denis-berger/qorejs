import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    Spinner { id: sp }

    Component.onCompleted: {
        // Spinner exists and has correct defaults.
        if (sp.running !== true) { console.error("FAIL: running default"); exit(1) }
        if (sp.style !== "dots") { console.error("FAIL: style default"); exit(1) }
        if (sp.interval !== 80)  { console.error("FAIL: interval default"); exit(1) }

        // Set style
        sp.style = "line";
        if (sp.style !== "line") { console.error("FAIL: setStyle"); exit(1) }

        // Invalid style is rejected.
        sp.style = "nonexistent";
        if (sp.style !== "line") { console.error("FAIL: invalid style accepted"); exit(1) }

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
