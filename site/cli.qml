// The command line for the tree of admin-tree.js, in a page. Around it is what
// examples/cli-admin.js does in a terminal; "Admin page" shows the same tree as a web page.
import QtQml
import Wui

Page {
    id: page
    title: "Command line"

    property var prompt: null       // held here, or it would be collected

    AdminDevice { id: device }

    Terminal {
        id: terminal
        css: ({ position: "fixed", inset: "0", height: "auto" })
        attrs: ({ "aria-label": page.title })
    }

    Component.onCompleted: {
        // From the last line up, where the prompt is.
        terminal.write("\x1b[999B" + [
            "Tab completes, ? helps. Lines to try:", "",
            "  /config/user print",
            "  /config/user add name=eva",
            "  /config/user print where role=viewer",
            "  /config/device",
            "  set brightness=200",
            "  restart service=ntp delay=5",
            "  /export", ""].join("\n"));
        const here = String(Qt.resolvedUrl(".")).replace("file://", "");
        const cli = require(here + "../../lib/cli.js");
        const core = require(here + "admin-tree.js").build(cli, { device: device });
        page.prompt = cli.runTui(core, { ttyDevice: terminal.device });
        terminal.focus();
    }
}
