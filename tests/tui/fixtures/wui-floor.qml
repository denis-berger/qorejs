import Wui

// Language-floor fixture (docs/wui/spec.md §3.2): names one in-floor and one
// out-of-floor script on the Page, and one in-floor script on an element —
// driven by test-wui-rung1.sh §13, which writes the .js files into its
// --web-root and greps the server log for exactly one warning.
Page {
    id: page
    title: "floor"
    scripts: ["good.js", "bad.js"]

    H1 { text: "floor fixture" }
    Button { text: "hook src"; scripts: ["element.js"]; onClicked: page.title = "clicked" }
}
