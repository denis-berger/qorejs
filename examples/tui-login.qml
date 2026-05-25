import QtQml 2.15
import Tui 1.0

// Login form — Input + Button. Tab to navigate, Enter to submit.
// Note: Input has no echoMode yet — password is shown in cleartext.

Screen {
    id: root

    Vbox {
        padding: 3

        Label { text: "Login Form"; fg: 0x00FF00 }
        Label { text: "" }

        Hbox {
            spacing: 1
            Label { text: "User:"; Tui.preferredWidth: 6 }
            Input {
                id: user
                placeholderText: "username"
                Tui.fillWidth: true
                focus: true
                onAccepted: pass.focus = true
            }
        }

        Hbox {
            spacing: 1
            Label { text: "Pass:"; Tui.preferredWidth: 6 }
            Input {
                id: pass
                placeholderText: "password"
                Tui.fillWidth: true
                focus: true
                onAccepted: {
                    console.log("Login: user=" + user.text + " pass=" + pass.text)
                    exit(0)
                }
            }
        }

        Label { text: "" }

        Hbox {
            spacing: 1

            Button {
                text: "Login"
                focus: true
                onClicked: {
                    console.log("Login: user=" + user.text + " pass=" + pass.text)
                    exit(0)
                }
            }
            Button {
                text: "Quit"
                focus: true
                onClicked: exit(0)
            }
        }
    }

    onInterrupted: exit(0)
    Timer { interval: 30000; running: true; onTriggered: exit(0) }
}
