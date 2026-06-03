import QtQml 2.15
import Tui 1.0

Screen {
    Hbox {
        padding: 1
        spacing: 2

        Vbox {
            Tui.preferredWidth: 30

            Label { text: "Tasks:" }

            List {
                id: tasks
                model: ["Build firmware", "Flash device", "Run tests",
                        "Generate report", "Deploy"]
                focus: true
                onCurrentIndexChanged: {
                    prog.value = (currentIndex + 1) / count;
                    status.text = "Selected: " + currentItem;
                }
            }
        }

        Vbox {
            Tui.fillWidth: true

            Label { text: "Progress:" }

            Progress {
                id: prog
                value: 0.2
                Tui.fillWidth: true
                showPercent: true
            }

            Label { id: status; text: "Selected: Build firmware" }
        }
    }
}
