import QtQml
import Wui

// For test-wui-terminal.sh, in a real browser.
Page {
    id: page
    property string typed
    Button { text: "before" }
    Terminal { id: term; css: ({ height: "176px" }) }
    WuiTerminalForm { id: form; ttyDevice: term.device }
    Terminal { id: log; classes: ["log"]; css: ({ height: "96px" }); onTyped: (text) => { page.typed += text; write(text.replace("\r", "\n")) } }
    P { attrs: ({ id: "state" }); text: [form.columns, form.rows, form.value, form.clicks, JSON.stringify(page.typed)].join(" ") }
    Component.onCompleted: { term.focus(); log.write("\x1b[1mlog\x1b[0m <b>\n") }
}
