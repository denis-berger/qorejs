import QtQml
import Tui
import Log
import LogView

// Fixture: three records with three different origins injected into one process
// ring — the shape a `qorejs --serve` host has (one LogCore, one engine per
// client). Two LogViews read that ring: one scoped to session "s1", one
// deliberately unscoped. Only the scoped one may drop the other session's record
// (a cross-tenant leak) and the un-attributed one (the host's own voice).
//
// Headless on purpose (QOREJS_TTY=buffer in the test): the assertions are the
// printed row contents, not the rendered screen, so this runs without a pty or
// pyte. Drives tests/tui/test-logview-origin.sh.
Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        LogView { id: scoped;   Tui.fillWidth: true; Tui.flexGrow: 1; originFilter: "s1" }
        LogView { id: unscoped; Tui.fillWidth: true; Tui.flexGrow: 1; originFilter: "" }
    }

    Component.onCompleted: {
        Log.muteChain(true);
        Log.trackOrigins(true);
        // inject() carries the origin through the record map verbatim, which is
        // what lets this be tested without two live sessions.
        Log.inject({ level: "inf", category: "net", msg: "own-session",
                     origin: "s1", time: Date.now() });
        Log.inject({ level: "inf", category: "net", msg: "other-session",
                     origin: "s2", time: Date.now() });
        Log.inject({ level: "inf", category: "net", msg: "host-record",
                     time: Date.now() });
    }

    // One turn later: the ring is fed by the deferred flush, so the views have
    // refreshed off Log.logged by now.
    Timer {
        interval: 200; running: true
        onTriggered: {
            // print() rides the same handler the mute suppresses — unmute or the
            // assertions never reach stdout.
            Log.muteChain(false);
            function dump(tag, view) {
                var msgs = [];
                for (var i = 0; i < view.rows.length; ++i)
                    msgs.push(view.rows[i].msg);
                print(tag + " " + msgs.join(","));
            }
            dump("SCOPED", scoped);
            dump("UNSCOPED", unscoped);
            Qt.exit(0);
        }
    }
}
