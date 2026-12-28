// A device with three faces: the panel on the wall, the page on a phone and the terminal in the
// cellar. All show the one thermostat of thermostat.qml, so what one of them changes, the others
// show.
//
//   qorejs --serve-web examples/wui/thermostat/app.qml --web-root examples/wui/thermostat/web \
//          --shared-state examples/wui/thermostat/thermostat.qml
//
// Then open the address in one window, /panel in another and /terminal in a third.
import QtQml
import Wui
import State

Page {
    id: page
    title: degrees(thermostat.temperature) + " Living room"
    stylesheets: ["thermostat.css"]

    function degrees(t) { return t.toFixed(1) + "°" }
    // A write goes to the device, and to all other pages from there.
    function warmer(by) { thermostat.setTarget(thermostat.target + by) }

    Router { mode: Router.Path }
    Thermostat { id: thermostat }

    Route {
        path: "/"
        delegate: Main {
            classes: ["phone"]
            H1 { text: "Living room" }
            P { classes: ["now"]; text: page.degrees(thermostat.temperature) }
            P { text: thermostat.doing }
            Div {
                classes: ["row"]
                Label { htmlFor: "target"; text: "Target" }
                Strong { text: page.degrees(thermostat.target) }
            }
            Input {
                attrs: ({ id: "target" })
                type: Input.Range; min: "5"; max: "30"; step: "0.5"
                value: String(thermostat.target)
                // Only what was moved here: a change from the device comes by, too.
                onValueChanged: if (Number(value) !== thermostat.target) thermostat.setTarget(Number(value))
            }
            Label {
                classes: ["row"]
                Span { text: "Switched on" }
                Input {
                    type: Input.Checkbox
                    attrs: ({ role: "switch" })
                    checked: thermostat.enabled
                    onCheckedChanged: if (checked !== thermostat.enabled) thermostat.setEnabled(checked)
                }
            }
        }
    }

    Route {
        path: "/panel"
        delegate: Main {
            classes: ["panel", thermostat.heating ? "hot" : ""]
            // Three quarters of a circle, 5 to 30 °C. A length of 100 is all of it.
            function along(t) { return 75 * (t - 5) / 25 }
            Svg {
                viewBox: "0 0 100 100"
                attrs: ({ "aria-hidden": "true" })
                G {
                    transform: "rotate(135 50 50)"
                    Circle { cx: 50; cy: 50; r: 44; attrs: ({ pathLength: 100, "stroke-dasharray": "75 100" }) }
                    Circle {
                        classes: ["temperature"]
                        cx: 50; cy: 50; r: 44
                        attrs: ({ pathLength: 100, "stroke-dasharray": along(thermostat.temperature) + " 100" })
                    }
                    Circle {
                        classes: ["target"]
                        cx: 50; cy: 50; r: 44
                        attrs: ({ pathLength: 100, "stroke-dasharray": "0.01 100", "stroke-dashoffset": -along(thermostat.target) })
                    }
                }
            }
            P { classes: ["now"]; text: page.degrees(thermostat.temperature) }
            P { text: thermostat.doing }
            Div {
                classes: ["row"]
                Button { text: "−"; attrs: ({ "aria-label": "Cooler" }); onClicked: page.warmer(-0.5) }
                Strong { text: page.degrees(thermostat.target) }
                Button { text: "+"; attrs: ({ "aria-label": "Warmer" }); onClicked: page.warmer(0.5) }
            }
        }
    }

    Route {
        path: "/terminal"
        delegate: Main {
            classes: ["cellar"]
            Terminal { id: terminal; attrs: ({ "aria-label": "Thermostat" }) }
            Cellar { ttyDevice: terminal.device }
            Component.onCompleted: terminal.focus()
        }
    }
}
