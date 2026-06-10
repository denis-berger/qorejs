import QtQml
import Tui as T

// SPIKE (Model B) — proves the canonical-host + appearance-delegate Button:
//   1. BINDING-faithful: text bound to a property tracks live mutation (the
//      exact case the replacement model froze in SPIKE-2).
//   2. COMPOSABLE: an author child (Label) renders beside the button chrome.
//   3. SKIN-SWAP: a skinned Button draws a different appearance, the QML
//      appearance reading the canonical host via the injected `host`.
// Handler/mouse faithfulness is already covered by the green PTY tests
// (test_tui_button_click/space/focus, test_tui_mouse_mode).
// Results to stderr so the alt-screen frame is not corrupted.
T.Screen {
    id: root
    property string dyn: "AAA"

    // A skin whose Button appearance is "<<text>>", reading the host.
    property T.Skin sk: T.Skin {
        components: ({ "Button": ac })
        property Component ac: Component {
            T.Item {
                contentHeight: 1
                contentWidth: 4 + host.text.length   // "<<" + text + ">>"
                onPaintRequested: function(p) {
                    p.text(0, 0, "<<" + host.text + ">>", -1, -1, 0);
                }
            }
        }
    }

    T.Vbox {
        T.Button { text: root.dyn }                       // (1) bound text
        T.Hbox {
            id: goBox
            T.Button { text: "Go"; T.Label { text: "X" } } // (2) author child
        }
        T.Item {
            skin: root.sk
            T.Button { text: "Hi" }                        // (3) skinned
        }
    }

    function has(s) { return root.inspect().indexOf(s) >= 0; }
    function need(cond, msg) {
        if (!cond) { console.error("SPIKE FAIL: " + msg + "\n" + root.inspect()); exit(1); }
        console.error("  ok  " + msg);
    }

    Component.onCompleted: {
        need(has("[ AAA ]"),  "1a bound text renders initial value");
        need(has("[ Go ]X"),  "2  author Label child renders beside chrome");
        need(has("<<Hi>>"),   "3  skinned Button uses skin appearance reading host");

        // 4. Internal appearance child is hidden from the QML children list.
        // The "Go" button has one author child (Label "X"); the appearance
        // delegate must not appear in .children.
        var goBtn = goBox.children[0];    // the Button inside the Hbox
        need(goBtn.children.length === 1, "4  appearance child hidden from children.length");
        need(goBtn.children[0].text === "X", "4b author child is at [0]");

        root.dyn = "BBBBB";    // mutate the binding source
        tick.start();
    }

    Timer {
        id: tick
        interval: 120
        onTriggered: {
            need(has("[ BBBBB ]"), "1b BINDING SURVIVED: text tracked live mutation");
            need(!has("[ AAA ]"),  "1c old value gone");
            console.error("SPIKE_MODELB_OK");
            exit(0);
        }
    }
}
