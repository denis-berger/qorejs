// The third face: the terminal in the cellar, beside the boiler. It is a screen made with Tui,
// for keys and mouse, on the same thermostat as the two others. app.qml has the place for it.
import QtQml
import Tui
import State

Screen {
    id: root
    mouseMode: Screen.Implicit
    function warmer(by) { thermostat.setTarget(thermostat.target + by) }
    function degrees(t) { return (t.toFixed(1) + "°").padStart(5) }

    Thermostat { id: thermostat }

    onKeyPressed: (key, text) => {
        if (text === "+") root.warmer(0.5);
        if (text === "-") root.warmer(-0.5);
    }

    Vbox {
        padding: 1
        spacing: 1
        Tui.fillWidth: true

        Hbox {
            Tui.fillWidth: true
            Label { text: "Living room"; Tui.flexGrow: 1 }
            Label { text: thermostat.doing; fg: thermostat.heating ? 0xe8643c : 0x9aa1ab }
        }
        Hbox {                                  // 5 to 30 °C, as on the panel
            spacing: 1
            Tui.fillWidth: true
            Label { text: "Now    " + root.degrees(thermostat.temperature) }
            Progress { Tui.flexGrow: 1; value: (thermostat.temperature - 5) / 25; fg: thermostat.heating ? 0xe8643c : 0x7f8a99 }
        }
        Hbox {
            spacing: 1
            Label { text: "Target " + root.degrees(thermostat.target) }
            Button { text: "-"; focus: true; onClicked: root.warmer(-0.5) }
            Button { text: "+"; focus: true; onClicked: root.warmer(0.5) }
        }
        Checkbox { text: "Switched on"; focus: true; checked: thermostat.enabled; onToggled: thermostat.setEnabled(checked) }
        Label { text: "Keys: + and -, Tab, Enter"; fg: 0x7f8a99 }
    }
}
