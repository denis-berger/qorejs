// A device dashboard — the Wui features a single-page app needs, in one file:
//
//   qorejs --serve-web examples/wui/dashboard.qml --web-root examples/wui/web --broadcast
//
// then open http://<device>:4242/ in as many browsers as you like.
//
//  - --broadcast: ONE document for every viewer. They all see the same live
//    numbers, the viewer counter, and a notice any of them posts. Without the
//    flag every tab gets its own instance (and its own notice) — try both.
//  - Router { mode: Router.Path }: real URLs. /processes and /proc/1 are deep
//    links; the address bar, back/forward and reload all work.
//  - Route: each page is built only while its URL matches — nothing on the
//    process table costs anything while you look at the overview, and the
//    /proc scan runs only while someone is on that page.
//  - Viewport vs CSS: the sidebar turning into a tab bar on a phone is pure
//    restyling, so it is an @media rule in dashboard.css and works everywhere.
//    Viewport is for when the TREE must differ: a narrow tab drops the load
//    sparkline and the State column. It follows each viewer's window — so
//    under --broadcast, one shared tree, it stays at its fallback ("wide").
//  - The keyed Repeater: the load history shifts every second, but a tick is
//    one new bar in and one old bar out — the other 29 bars are not touched.
//  - html + escapeHtml(): the notice banner is markup around viewer-typed text.
//  - a client hook: the overview chart is a <canvas> handed to the "chart"
//    hook in web/dashboard.js (Page.scripts). The samples travel as STATE
//    (data-points), so any viewer draws the same line; a click comes back as
//    the element's `picked` signal.
//  - Dialog + showModal() (§9.15a): the kill confirm. A modal, not an inline
//    confirm, because the target comes from the URL and the screen may be
//    shared (--broadcast) — an inline second click can race another viewer.
//    Modality is per-viewer action: the confirm opens only on the viewer who
//    clicked, while killPid (a kill is pending) is shared.
//  - Alarms (§9.12a capability elements): a load, memory or temperature
//    breach raises a browser Notification and plays a SoundEffect
//    (web/alarm.wav). Raised from the sampling Timer — outside any event
//    handler — they reach EVERY viewer; "Test alarm" is called from a click,
//    so it reaches only the browser that clicked. Notifications need a
//    secure context (https, or localhost) and a click to ask: the "alerts"
//    button in the header asks inside the click (requestOnClick). Sound works
//    over plain http too, once the page saw any click.
//
// Reads /proc and /sys, so Linux only. It uses the qorejs globals (QFile, Fs,
// QSysInfo): a --serve-web document runs in a qorejs engine.
import QtQml
import Wui

Page {
    id: page
    title: hostname + " — dashboard"
    stylesheets: ["dashboard.css"]
    scripts: ["dashboard.js"]

    // perViewer: under --broadcast every viewer keeps its own location — one
    // watches the overview while another digs into a process. Without
    // --broadcast it is ignored (one viewer, nothing to diverge).
    Router { id: router; mode: Router.Path; perViewer: true }
    Viewport { id: vp }
    readonly property bool narrow: vp.breakpoint === "narrow"
    // §9.18a: routes are per viewer — things that depend on "the" path can't
    // be server bindings then (the "nav" hook does them client-side).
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
    // The sparkline's full scale: the next power of two above the busiest
    // sample. It moves rarely, so a tick normally restyles nothing but the
    // newest bar; when it does move, every bar is restyled once.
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
        // Reassign, never mutate (a mutated array notifies nothing).
        history = history.concat({ seq: ++seq, v: load[0] }).slice(-30);
    }

    // A pid is a URL segment — i.e. user input. Never let it pick the file.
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
    // Raised on the way up, cleared only well below (hysteresis), so a value
    // hovering at the line does not ring every second.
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
    // From the Timer: every viewer. From a click handler: that viewer only
    // (§9.12a rule 14) — the same two calls, routed by where they run.
    function ring(list) {
        alertNote.show({ title: hostname + ": " + list.join(", "), body: list.map(alarmLine).join(" · ") })
            .then(null, (e) => quiet(e) || console.log("alarm notification:", e.reason));
        alarmSound.play().then(null, (e) => quiet(e) || console.log("alarm sound:", e.reason));
    }
    function quiet(e) {                      // nobody watching, or a page without https
        return e.reason === "disconnected" || e.reason === "insecure";
    }

    // The confirm's OK. pid 1 and ourselves are off limits — the guard lives
    // HERE, not in the button, so it holds for every path that calls this.
    // An engine in a browser (site/) has no processes at all.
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

    // A ring gauge in SVG (§9.19a): the track and the value are two circles,
    // the value drawn as a dash of `frac` of the circumference, starting at
    // 12 o'clock. `hot` switches the colour through CSS.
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
    // The /proc scan's Timer lives inside the /processes Route below: under
    // perViewer the document's path is not any single viewer's, but the route
    // lives while SOMEONE is on it — which is exactly when the scan is wanted.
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
        // The alarm's two capability elements live here, outside every
        // Route, so each viewer has them whatever page it is on. The
        // Notification sits IN the button: requestOnClick asks for permission
        // inside the browser's own click handler (§9.12a rule 8).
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

    // Shared with every viewer in broadcast mode: viewer-typed text inside
    // markup, so it is escaped.
    Div {
        classes: ["notice"]
        visible: page.notice !== ""
        html: "<strong>Notice</strong> " + escapeHtml(page.notice) + " "
        Button { text: "dismiss"; onClicked: page.notice = "" }
    }

    Div {
        classes: ["layout"]

        // A sidebar on a wide screen, a tab bar on a narrow one — the same
        // nodes, restyled by an @media rule (dashboard.css): no traffic, and it
        // works in broadcast mode too. With perViewer the address bar is not
        // document state, so NO server-side binding can mark the current tab:
        // the "nav" hook (web/dashboard.js) marks it client-side.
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
                        // One bar per sample, keyed by its sequence number: a tick
                        // adds one and drops one, nothing else moves on the wire.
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
                    // The same history as the sparkline, as a real chart: the
                    // canvas is drawn by the "chart" hook (web/dashboard.js),
                    // the samples travel as state, the click comes back as a
                    // signal. Works on a narrow screen too, where the
                    // sparkline is dropped.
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
                        // A native <meter>: the browser colours it by low/high/optimum.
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
                        // Folded by default; a viewer's open/close is theirs
                        // (per connection) and writes back like an input.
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
                    // The scan reads every /proc/<pid>/status: only while
                    // someone looks at this page (the delegate — and its
                    // Timer — exist only while a viewer is on the route).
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
                            // Keyed by pid: a re-sort moves rows, it does not rebuild them.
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
                    // Re-read every 2 s, and whenever the URL moves to another pid
                    // (the delegate is kept; `params` changes under it).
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
                    // The kill confirm (§9.15a): a MODAL, not an inline
                    // confirm, because the pid comes from the URL and the
                    // screen may be shared — under --broadcast an inline
                    // second click could race another viewer. showModal()
                    // opens the dialog on the clicking VIEWER only; killPid
                    // (a kill is pending) is document state, so co-viewers
                    // see the Kill button lock while the clicker decides.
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
                        // Every close path — Kill, Cancel, Escape — lands here.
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

            // Routes are independent: "not found" is simply none of them
            // matching. Under perViewer that is a per-VIEWER fact (the
            // address bar, not document state), so the "nav" hook shows and
            // words it client-side; the server-side binding stands for the
            // shared-route (non-perViewer) case.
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
