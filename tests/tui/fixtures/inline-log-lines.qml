import QtQml
import Tui

// For test-tui-render-cells.js: messages of one line, of several, of more than the
// region has, wider than the terminal, and with a line end of their own.
InlineRegion {
    id: region
    regionHeight: 3

    Label { text: "REGION-A" }
    Label { text: "REGION-B" }
    Label { text: "REGION-C" }

    function messages() {
        region.log("one")
        region.log("two-1\ntwo-2\ntwo-3")
        region.log("three")
        region.log("L".repeat(130) + "END")
        region.log("five-1\nfive-2\nfive-3\nfive-4\nfive-5")
        region.log("six\n")
        region.log("\x1b[31mred")
        region.log("last")
    }
}
