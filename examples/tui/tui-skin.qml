#!/usr/bin/env qorejs
// TUI Skins (v0.11, Tier 2 — Model B) — a Skin swaps how widgets *look*,
// without touching their state, behavior, or bindings.
//
//   run:  qorejs examples/tui/tui-skin.qml
//
// A `Skin` is a `widget-name -> Component` map.  When a widget has a skin in
// scope, it keeps being the canonical object (text/checked/clicked/bindings
// all live on it) and an internal appearance child — the skin's Component, fed
// the widget as `host` — draws the chrome.  The same `Button {}` therefore
// renders differently under different skins, with identical behavior.
//
//   - The whole app uses a custom "rounded" skin (bracket-drawn chrome).
//   - The right panel sets its own skin (a minimal "ascii" look) — a scoped
//     override: only that subtree restyles.
//   - Tab / arrows move focus; Space toggles the focused checkbox / clicks a
//     button (behavior is unchanged by the skin).
//   - Ctrl-C quits.

import QtQml
import Tui

Screen {
    id: root
    mouseMode: Screen.Implicit

    // ── A custom "rounded" skin: bracketed chrome reading the host widget. ──
    property Skin rounded: Skin {
        name: "rounded"
        components: ({ "Button": bRounded, "Checkbox": cRounded })

        property Component bRounded: Component {
            Item {
                contentHeight: 1
                contentWidth: Render.textWidth(host.text) + 4   // "( " text " )"
                onPaintRequested: function(p) {
                    var fg = host.activeFocus ? 0 : 0x88ccff;
                    var bg = host.activeFocus ? 0x88ccff : -1;
                    p.text(0, 0, "( " + host.text + " )", fg, bg, 0);
                }
            }
        }
        property Component cRounded: Component {
            Item {
                contentHeight: 1
                contentWidth: Render.textWidth(host.text) + 4   // "(o) " / "( ) "
                onPaintRequested: function(p) {
                    var mark = host.checked ? "(o) " : "( ) ";
                    var fg = host.activeFocus ? 0xffff88 : -1;
                    p.text(0, 0, mark + host.text, fg, -1, 0);
                }
            }
        }
    }

    // ── A minimal "ascii" skin for the scoped subtree. ──────────────────────
    property Skin ascii: Skin {
        name: "ascii"
        components: ({ "Button": bAscii, "Checkbox": cAscii })

        property Component bAscii: Component {
            Item {
                contentHeight: 1
                contentWidth: Render.textWidth(host.text) + 4   // "<< text >>"
                onPaintRequested: function(p) {
                    var a = host.activeFocus ? Attr.Reverse : 0;
                    p.text(0, 0, "<<" + host.text + ">>", -1, -1, a);
                }
            }
        }
        property Component cAscii: Component {
            Item {
                contentHeight: 1
                contentWidth: Render.textWidth(host.text) + 4   // "[x] " / "[ ] "
                onPaintRequested: function(p) {
                    var mark = host.checked ? "[x] " : "[ ] ";
                    var a = host.activeFocus ? Attr.Reverse : 0;
                    p.text(0, 0, mark + host.text, -1, -1, a);
                }
            }
        }
    }

    skin: rounded   // app-wide skin

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1
        spacing: 1

        Label { text: "  Skins: one Skin object restyles every widget. Tab to move, Space to toggle." }

        Hbox {
            Tui.fillWidth: true
            spacing: 3

            // ── Left: the app-wide "rounded" skin ───────────────────
            Vbox {
                border: true
                borderTitle: " rounded (app skin) "
                padding: 1
                spacing: 1
                Button   { text: "Save";  focus: true }
                Button   { text: "Cancel"; focus: true }
                Checkbox { text: "Wrap lines"; checked: true; focus: true }
            }

            // ── Right: a scoped override to the "ascii" skin ────────
            Vbox {
                border: true
                borderTitle: " ascii (scoped skin) "
                padding: 1
                spacing: 1
                skin: root.ascii   // overrides the app skin for this subtree only

                Button   { text: "Save";  focus: true }
                Button   { text: "Cancel"; focus: true }
                Checkbox { text: "Wrap lines"; checked: true; focus: true }
            }
        }

        Label { text: "  Same widgets, same behavior — only the appearance differs. Ctrl-C to quit." }
    }
}
