import Wui

// Three scripts, one of them too new (docs/wui/spec.md §3.2). test-wui-rung1.sh writes them and
// looks for the one warning.
Page {
    id: page
    title: "floor"
    scripts: ["good.js", "bad.js"]

    H1 { text: "floor fixture" }
    Button { text: "hook src"; scripts: ["element.js"]; onClicked: page.title = "clicked" }
}
