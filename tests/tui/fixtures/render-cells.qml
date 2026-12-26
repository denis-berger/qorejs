import QtQml
import Tui

// For test-tui-render-cells.js, which plays its output back into a Terminal.
Screen {
    property alias popup: popup

    Label { text: "日本日本日本日本日本|end" }
    Label { text: "abcdefghijklmnopqrst|end" }
    Label { text: "Größe 20 °C • ok ─ 👍|end" }
    Label { text: "gray"; fg: 0x555555 }
    Label { text: "normal"; fg: 0xcd0000 }
    Label { text: "bright"; fg: 0xff0000 }
    Popup { id: popup; visible: false; x: 5; y: 0; width: 6; height: 2; border: true; Label { text: "" } }
}
