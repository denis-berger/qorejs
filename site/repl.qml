// The REPL of `qorejs -i` in a page. It runs in the engine of this document, so what is typed
// there can change the page.
import QtQml
import Wui

Page {
    id: page
    title: "REPL"

    property string text: "Change me"
    property int level: 40
    property var prompt: null       // held here, or it would be collected

    Main {
        css: ({ position: "fixed", inset: "0", display: "flex", flexDirection: "column", font: "16px system-ui",
                colorScheme: "light dark", background: "Canvas", color: "CanvasText" })
        Div {
            css: ({ display: "flex", alignItems: "center", gap: "1rem", padding: "0.5rem 1rem" })
            Strong { text: page.text }
            Progress { value: page.level; max: 100; css: ({ flex: "1" }); attrs: ({ "aria-label": "Level" }) }
            Span { text: page.level }
        }
        Terminal {
            id: terminal
            css: ({ flex: "1", height: "auto", minHeight: "0" })
            attrs: ({ "aria-label": page.title })
        }
    }

    Component.onCompleted: {
        // From the last line up, where the prompt is.
        terminal.write("\x1b[999B" + [
            "`page` is this document, Tab completes.",
            "Some lines to try:", "",
            "  page.text = \"Hello\"",
            "  page.level += 10",
            "  t = setInterval(()=>page.level++, 99)",
            "  clearInterval(t)",
            "  Fs.list(\"/proc\")",
            "  QSysInfo.prettyProductName()", ""].join("\n"));
        (function () { return this; })().page = page;       // a global with that name
        const repl = Qt.createComponent("qrc:/qorejs/repl-tui.qml");
        page.prompt = repl.createObject(null, { ttyDevice: terminal.device });
        terminal.focus();
    }
}
