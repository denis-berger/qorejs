// A device dashboard: what a page needs of Wui, in one file.
//
//   qorejs --serve-web examples/wui/dashboard.qml --web-root examples/wui/web --broadcast
//
// then http://<device>:4242/ in as many browsers as you like. docs/wui/README.md has the details.
//
//  - --broadcast: one document for everybody, with the same numbers and the same notice. Without
//    it each tab has its own.
//  - Router { mode: Router.Path }: /processes and /proc/1 are links, and back and reload work.
//  - Route: a page exists only while somebody is on it, and so does its scan of /proc.
//  - CSS makes the sidebar a tab bar on a phone (@media in dashboard.css). Viewport is for a tree
//    that differs: a narrow tab has no sparkline. With --broadcast it stays "wide".
//  - Repeater with a keyField: each second one new bar and one less, the others stay.
//  - html with escapeHtml() for the notice, which a visitor typed.
//  - A hook in web/dashboard.js draws the chart on a <canvas>. The samples are in data-points, a
//    click comes back as `picked`.
//  - Dialog with showModal(): the kill confirm, only at the visitor who clicked.
//  - Notification and SoundEffect for alarms. From a Timer they go to every visitor, from a click
//    to that one. A Notification needs https or localhost, and a click that asks for permission.
//
// Reads /proc and /sys, so Linux only.
import QtQml
import Wui

Page {
    id: page
    title: hostname + " — dashboard"
    stylesheets: ["dashboard.css"]
    scripts: ["dashboard.js"]

    // perViewer: with --broadcast each visitor has a location. It does nothing without.
    Router { id: router; mode: Router.Path; perViewer: true }
    Viewport { id: vp }
    readonly property bool narrow: vp.breakpoint === "narrow"
    // No binding can depend on "the" path then: the "nav" hook does that in the browser.
    readonly property bool perView: router.perViewer && page.broadcast

    // --- identity, read once ---------------------------------------------------
    readonly property string hostname: QSysInfo.machineHostName()
    readonly property string kernel: QSysInfo.kernelType() + " " + QSysInfo.kernelVersion()
    property int cores: 1
    property string zone: ""                 // a thermal zone, if the host has one

    // --- live state: plain properties ARE the store ------------------------------
    property real uptime: 0
    property var load: [0, 0, 0]
    property int memTotalKb: 0
    property int memAvailKb: 0
    property real tempC: -1
    property int procCount: 0
    property var history: []                 // [{ seq, v }] — the last 30 load samples
    property int seq: 0
    property var procs: []                   // top processes by memory: [{ pid, name, state, rssKb }]
    property string notice: ""
    property int killPid: 0                  // a kill is pending on this pid — shared (§9.15a)
    property var picked: null                // { index, value } — a chart click
    property real loadAlarmAt: 0             // load1 at or above: alarm (cores, once known)
    property var raised: []                  // the alarms up now: "load", "memory", "temperature"

    readonly property real memUsedPct: memTotalKb ? 100 * (1 - memAvailKb / memTotalKb) : 0
    // Full scale: the next power of two above the highest sample. It moves rarely, and only
    // then every bar changes.
    readonly property real sparkScale:
        Math.pow(2, Math.ceil(Math.log2(Math.max(1, ...history.map(h => h.v)))))

    // --- reading /proc -------------------------------------------------------------
    function readText(path) {
        var f = new QFile(path);
        if (!f.open(QIODevice.ReadOnly)) return "";
        var s = String(f.readAll());         // readAll, never atEnd(), on /proc (quirk #14)
        f.close();
        return s;
    }
    function fields(text) {                  // "Key:   value" lines -> { Key: "value" }
        var out = {};
        text.split("\n").forEach(l => {
            var i = l.indexOf(":");
            if (i > 0) out[l.slice(0, i)] = l.slice(i + 1).trim();
        });
        return out;
    }
    function kb(s) { return parseInt(s, 10) || 0 }

    function sample() {
        uptime = parseFloat(readText("/proc/uptime")) || 0;
        var la = readText("/proc/loadavg").split(" ");
        load = [parseFloat(la[0]) || 0, parseFloat(la[1]) || 0, parseFloat(la[2]) || 0];
        procCount = parseInt((la[3] || "").split("/")[1], 10) || 0;
        var m = fields(readText("/proc/meminfo"));
        memTotalKb = kb(m.MemTotal);
        memAvailKb = kb(m.MemAvailable);
        if (zone) {
            var t = parseFloat(readText(zone));
            tempC = t > 1000 ? t / 1000 : t;
        }
        // A new array: a changed one notifies nobody.
        history = history.concat({ seq: ++seq, v: load[0] }).slice(-30);
    }

    // The pid is from the URL, so from anybody: it must not pick another file.
    function procInfo(pid) {
        if (!/^[0-9]+$/.test(String(pid))) return null;
        var st = fields(readText("/proc/" + pid + "/status"));
        if (!st.Name) return null;
        var cmd = readText("/proc/" + pid + "/cmdline").replace(/\u0000/g, " ").trim();
        return { pid: Number(pid), name: st.Name, state: st.State || "", rssKb: kb(st.VmRSS),
                 threads: parseInt(st.Threads, 10) || 0, ppid: parseInt(st.PPid, 10) || 0,
                 cmdline: cmd || "[" + st.Name + "]" };
    }
    function scanProcs() {
        var all = Fs.list("/proc").filter(n => /^[0-9]+$/.test(n)).map(pid => {
            var st = fields(readText("/proc/" + pid + "/status"));
            return { pid: Number(pid), name: st.Name || "?", state: (st.State || "").charAt(0),
                     rssKb: kb(st.VmRSS) };
        });
        all.sort((a, b) => b.rssKb - a.rssKb);
        procs = all.slice(0, 15);
    }

    function duration(s) {
        var d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600), m = Math.floor(s % 3600 / 60);
        return (d ? d + "d " : "") + (d || h ? h + "h " : "") + m + "m";
    }
    function mib(k) { return (k / 1024).toFixed(k < 102400 ? 1 : 0) + " MiB" }

    // --- alarms ----------------------------------------------------------------------
    // Up at the limit, down well below it, or a value near it would ring each second.
    function checkAlarms() {
        var was = raised;
        var hold = (name, up, down) => was.indexOf(name) >= 0 ? !down : up;
        var now = [];
        if (hold("load", load[0] >= loadAlarmAt, load[0] < loadAlarmAt * 0.8)) now.push("load");
        if (hold("memory", memUsedPct >= 90, memUsedPct < 85)) now.push("memory");
        if (tempC >= 0 && hold("temperature", tempC >= 80, tempC < 75)) now.push("temperature");
        if (now.join() !== was.join()) raised = now;
        var fresh = now.filter(a => was.indexOf(a) < 0);
        if (fresh.length) ring(fresh);
    }
    function alarmLine(a) {
        return a === "load" ? "load " + load[0].toFixed(2) + " ≥ " + loadAlarmAt.toFixed(1)
             : a === "memory" ? "memory " + Math.round(memUsedPct) + "% ≥ 90%"
             : a === "temperature" ? "temperature " + tempC.toFixed(1) + " °C ≥ 80 °C"
             : "a test alarm — only the browser that clicked gets it";
    }
    // From the Timer to every visitor, from a click to that one.
    function ring(list) {
        alertNote.show({ title: hostname + ": " + list.join(", "), body: list.map(alarmLine).join(" · ") })
            .then(null, (e) => quiet(e) || console.log("alarm notification:", e.reason));
        alarmSound.play().then(null, (e) => quiet(e) || console.log("alarm sound:", e.reason));
    }
    function quiet(e) {                      // nobody watching, or a page without https
        return e.reason === "disconnected" || e.reason === "insecure";
    }

    // OK in the dialog. Not for pid 1 and ourselves, whoever calls it; in a browser (site/)
    // there are no processes.
    function doKill() {
        var pid = killPid;
        var ok = pid > 1 && pid !== Sys.pid && typeof QProcess !== "undefined";
        if (ok) {
            var p = new QProcess();
            p.start("kill", [String(pid)]);
        }
        notice = ok ? "killed process " + pid : "refused to kill pid " + pid;
        killPid = 0;
    }

    // A ring: two circles, the value as a dash of so much of the circumference, from 12 o'clock.
    component Gauge: Svg {
        property real frac: 0
        property bool hot: false
        property string label
        readonly property real circ: 2 * Math.PI * 42
        classes: hot ? ["gauge", "hot"] : ["gauge"]
        viewBox: "0 0 100 100"
        Circle { classes: ["track"]; cx: 50; cy: 50; r: 42 }
        Circle {
            classes: ["value"]; cx: 50; cy: 50; r: 42; transform: "rotate(-90 50 50)"
            visible: frac > 0          // a round cap would leave a dot at 0
            attrs: ({ "stroke-dasharray": (Math.max(0, Math.min(1, frac)) * circ).toFixed(1) + " " + circ.toFixed(1) })
        }
        Text { x: 50; y: 50; textAnchor: "middle"; dominantBaseline: "central"; text: label }
    }

    Timer { interval: 1000; running: true; repeat: true; onTriggered: { page.sample(); page.checkAlarms() } }
    // The Timer for /proc is in the Route below, which exists while somebody is on it.
    Component.onCompleted: {
        cores = Math.max(1, (readText("/proc/cpuinfo").match(/^processor\s*:/mg) || []).length);
        loadAlarmAt = cores;
        var zones = Fs.glob("/sys/class/thermal/thermal_zone*/temp");
        if (zones.length) zone = zones[0];
        sample();
    }

    // --- chrome ----------------------------------------------------------------------
    Header {
        classes: ["top"]
        H1 { text: page.hostname }
        Small { text: page.kernel + " · up " + page.duration(page.uptime) }
        Small {
            classes: ["alarm"]
            visible: page.raised.length > 0
            text: "ALARM " + page.raised.join(", ")
        }
        // Outside of every Route: each visitor has the two, on any page. The Notification is
        // in the Button, since a browser asks for permission only inside a click.
        Button {
            classes: ["bell"]
            text: page.broadcast ? "alerts"
                  : alertNote.permission === "granted" ? "alerts on"
                  : alertNote.permission === "denied" ? "alerts blocked"
                  : alertNote.permission === "unavailable" ? "alerts: " + alertNote.reason
                  : "enable alerts"
            title: "Desktop notifications for alarms — asked in this browser"
            Notification {
                id: alertNote
                requestOnClick: true
                tag: "dashboard-alarm"             // a new alarm replaces the last one
            }
        }
        SoundEffect { id: alarmSound; source: "alarm.wav"; volume: 0.7 }
        Small {
            classes: ["watching"]
            visible: page.broadcast
            text: page.viewers + (page.viewers === 1 ? " viewer" : " viewers")
        }
    }

    // A visitor's text inside of markup: escaped.
    Div {
        classes: ["notice"]
        visible: page.notice !== ""
        html: "<strong>Notice</strong> " + escapeHtml(page.notice) + " "
        Button { text: "dismiss"; onClicked: page.notice = "" }
    }

    Div {
        classes: ["layout"]

        // Sidebar or tab bar, by CSS. The "nav" hook (web/dashboard.js) marks the current tab,
        // since with perViewer the location is none of the document's.
        Nav {
            hook: "nav"
            A { href: "/"; text: "Overview" }
            A { href: "/processes"; text: "Processes" }
            A { href: "/about"; text: "About" }
        }

        Main {
            Route {
                path: "/"
                delegate: Section {
                    classes: ["cards"]

                    Article {
                        classes: ["card"]
                        H2 { text: "Load" }
                        Gauge { frac: page.load[0] / page.loadAlarmAt; hot: page.raised.indexOf("load") >= 0
                                label: page.load[0].toFixed(2) }
                        Small { text: "5 min " + page.load[1].toFixed(2) + " · 15 min " + page.load[2].toFixed(2)
                                      + " · " + page.cores + " cores"
                                      + (page.narrow ? "" : " · graph 0–" + page.sparkScale) }
                        // Keyed by sequence number.
                        Div {
                            classes: ["spark"]
                            visible: !page.narrow
                            Repeater {
                                model: page.history
                                keyField: "seq"
                                delegate: Span {
                                    css: ({ height: Math.round(100 * modelData.v / page.sparkScale) + "%" })
                                    title: modelData.v.toFixed(2)
                                }
                            }
                        }
                    }
                    // The same as a chart, on a narrow screen as well.
                    Article {
                        classes: ["card", "wide"]
                        H2 { text: "Load, last 30 samples" }
                        Element {
                            tag: "canvas"
                            hook: "chart"
                            attrs: ({
                                "width": 640, "height": 160,
                                "data-points": JSON.stringify(page.history.map(h => h.v)),
                                "data-mark": page.picked ? page.picked.index : -1
                            })
                            signal picked(var point)
                            onPicked: (point) => page.picked = point
                        }
                        Small {
                            text: page.picked
                                  ? "picked sample " + page.picked.index + ": load " + page.picked.value.toFixed(2)
                                  : "click the chart to pick a sample"
                        }
                    }
                    Article {
                        classes: ["card"]
                        H2 { text: "Memory" }
                        P { classes: ["big"]; text: Math.round(page.memUsedPct) + "%" }
                        // The browser colours it by low, high and optimum.
                        Meter { classes: ["mem"]; value: page.memUsedPct; max: 100; low: 70; high: 90; optimum: 0 }
                        Small { text: page.mib(page.memTotalKb - page.memAvailKb) + " of " + page.mib(page.memTotalKb) }
                    }
                    Article {
                        classes: ["card"]
                        H2 { text: "Temperature" }
                        Gauge { frac: page.tempC < 0 ? 0 : page.tempC / 100; hot: page.raised.indexOf("temperature") >= 0
                                label: page.tempC < 0 ? "—" : page.tempC.toFixed(1) + "°" }
                        Small { text: page.zone ? page.zone.split("/").slice(-2, -1)[0] : "no thermal zone" }
                    }
                    Article {
                        classes: ["card"]
                        H2 { text: "Alarms" }
                        P { classes: ["big"]; text: page.raised.length ? page.raised.join(", ") : "none" }
                        // Open or closed for each visitor.
                        Details {
                            Summary { text: "load ≥ " + page.loadAlarmAt.toFixed(1) + " · memory ≥ 90% · temp ≥ 80 °C" }
                            Div {
                            classes: ["bar"]
                            Button { text: "−"; title: "load alarm lower"
                                     onClicked: page.loadAlarmAt = Math.max(0.5, page.loadAlarmAt - 0.5) }
                            Button { text: "+"; title: "load alarm higher"; onClicked: page.loadAlarmAt += 0.5 }
                            Button { text: "Test alarm"; onClicked: page.ring(["test"]) }
                            }
                        }
                    }
                    Article {
                        classes: ["card"]
                        H2 { text: "Processes" }
                        P { classes: ["big"]; text: String(page.procCount) }
                        Small { A { href: "/processes"; text: "top by memory →" } }
                    }
                    Article {
                        classes: ["card", "wide"]
                        H2 { text: "Notice" }
                        Input {
                            placeholder: page.broadcast ? "Post a notice to every viewer — Enter"
                                                        : "Post a notice — Enter"
                            maxLength: 200
                            onEnterPressed: (text) => { page.notice = text.trim(); value = "" }
                        }
                    }
                }
            }

            Route {
                path: "/processes"
                delegate: Section {
                    // Only while somebody is on this page.
                    Timer {
                        interval: 2000; repeat: true; triggeredOnStart: true
                        running: true
                        onTriggered: page.scanProcs()
                    }
                    H2 { text: "Top processes by memory" }
                    Table {
                        Thead {
                            Tr {
                                Th { text: "PID" }
                                Th { text: "Name" }
                                Th { text: "State"; visible: !page.narrow }
                                Th { text: "Memory"; classes: ["num"] }
                            }
                        }
                        Tbody {
                            // Keyed by pid: sorting moves rows, it does not build them.
                            Repeater {
                                model: page.procs
                                keyField: "pid"
                                delegate: Tr {
                                    Td { text: String(modelData.pid) }
                                    Td { A { href: "/proc/" + modelData.pid; text: modelData.name } }
                                    Td { text: modelData.state; visible: !page.narrow }
                                    Td { classes: ["num"]; text: page.mib(modelData.rssKb) }
                                }
                            }
                        }
                    }
                    Small { visible: page.procs.length === 0; text: "scanning…" }
                }
            }

            Route {
                path: "/proc/:pid"
                delegate: Section {
                    id: detail
                    // Again every 2 s and with another pid: the delegate stays, `params` changes.
                    property int tick: 0
                    readonly property var info: (tick, page.procInfo(params.pid))
                    Timer { interval: 2000; running: true; repeat: true; onTriggered: detail.tick++ }

                    H2 { text: detail.info ? detail.info.name + " · " + params.pid
                                           : "Process " + params.pid + " is gone" }
                    Table {
                        visible: !!detail.info
                        Tbody {
                            Tr {
                                Th { text: "Command" }
                                Td { Code { text: detail.info ? detail.info.cmdline : "" } }
                            }
                            Tr {
                                Th { text: "State" }
                                Td { text: detail.info ? detail.info.state : "" }
                            }
                            Tr {
                                Th { text: "Memory" }
                                Td { text: detail.info ? page.mib(detail.info.rssKb) : "" }
                            }
                            Tr {
                                Th { text: "Threads" }
                                Td { text: detail.info ? String(detail.info.threads) : "" }
                            }
                            Tr {
                                Th { text: "Parent" }
                                Td {
                                    // pid 1's parent is 0, the kernel: nothing to link to
                                    text: detail.info && detail.info.ppid > 0 ? "" : "—"
                                    A {
                                        visible: !!detail.info && detail.info.ppid > 0
                                        href: detail.info ? "/proc/" + detail.info.ppid : "/"
                                        text: detail.info ? String(detail.info.ppid) : ""
                                    }
                                }
                            }
                        }
                    }
                    // A dialog and no second click in the page: the page may be shared, and another
                    // visitor could move it on in between. It opens at the one who clicked; killPid
                    // is for all, so the others see the button locked.
                    Div {
                        classes: ["bar"]
                        visible: !!detail.info
                        Button {
                            text: page.killPid > 0 ? "kill pending…" : "Kill…"
                            disabled: page.killPid > 0
                            onClicked: { page.killPid = detail.info.pid; killConfirm.showModal() }
                        }
                    }
                    Dialog {
                        id: killConfirm
                        H2 { text: "Kill process " + page.killPid + "?" }
                        P { text: "SIGTERM, no undo. pid 1 and the dashboard itself are refused." }
                        Div {
                            classes: ["bar"]
                            Button { text: "Cancel"; onClicked: killConfirm.close() }
                            Button { text: "Kill"; onClicked: { page.doKill(); killConfirm.close() } }
                        }
                        // Kill, Cancel and Escape end here.
                        onClosed: page.killPid = 0
                    }
                    P { A { href: "/processes"; text: "← all processes" } }
                }
            }

            Route {
                path: "/about"
                delegate: Section {
                    classes: ["about"]
                    H2 { text: "About this page" }
                    P { html: "A <strong>Wui</strong> document: QML that runs <em>on the device</em> and is "
                              + "rendered by your browser. The browser holds no state and no code of the app — "
                              + "every number here was read from <code>/proc</code> by the device." }
                    P { html: page.broadcast
                              ? "This server runs with <code>--broadcast</code>: every viewer shares this one "
                                + "document — " + page.viewers + " right now."
                              : "Each browser tab has its own instance of this document. Restart the server "
                                + "with <code>--broadcast</code> to share one." }
                    P { html: "Try <a href=\"/proc/1\">/proc/1</a> as a deep link, the back button, a "
                              + "narrow window, or a reload — and look at the source: "
                              + "<code>examples/wui/dashboard.qml</code>." }
                    P { visible: page.broadcast
                        html: "With <code>perViewer</code>, one viewer can be here while another "
                              + "watches the chart — the document is shared, the routes are yours." }
                }
            }

            // No Route matches. With perViewer that differs between the visitors, so the "nav"
            // hook shows it; the binding is for the case without.
            Section {
                attrs: ({ "data-k": "notfound" })
                visible: !page.perView
                         && router.path !== "/" && router.path !== "/processes" && router.path !== "/about"
                         && router.match("/proc/:pid") === null
                H2 { text: "Nothing at " + router.path }
                P { A { href: "/"; text: "← overview" } }
            }
        }
    }
}
