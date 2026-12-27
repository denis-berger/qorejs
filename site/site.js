// The page around the examples (plans/034-wui-github-pages.md): it starts the engine once,
// hands it the files of the chosen example and connects the engine with the pane that
// shows it. #<name> in the address is the example.
//
// <html data-state> is "loading", "running" or "error" (site.css, the tests).
(function () {
    "use strict";

    const MADE_UP = " The numbers here are made up, since a browser has no /proc.";
    const EXAMPLES = [
        { name: "hello", title: "Hello",
          about: "Clicks and input change properties of the document, and what depends on them follows.",
          files: ["hello.qml", "hello.css"] },
        { name: "todo", title: "TodoMVC",
          about: "A list whose rows keep their state, editing in place, and a filter that is part of the address.",
          files: ["todo.qml", "todo.css"] },
        { name: "hooks", title: "Client hooks",
          about: "Browser code for what a document cannot say: a canvas, a log that follows new lines, the clipboard." + MADE_UP,
          files: ["hooks.qml", "hooks.js", "hooks.css"] },
        { name: "dashboard", title: "Dashboard",
          about: "A device dashboard with several pages, a dialog, SVG gauges and an alarm." + MADE_UP,
          files: ["dashboard.qml", "dashboard.js", "dashboard.css"] }
    ];
    // Everything the page loads is of its own version (fill.cmake), whatever a browser
    // has kept of an earlier one.
    const VERSION = new URL(document.currentScript.src).search;
    const $ = (id) => document.getElementById(id);

    function state(name, text) {
        document.documentElement.dataset.state = name;
        $("status").textContent = name === "loading" ? text : "";
        $("error").textContent = name === "error" ? text : "";
    }

    // --- the engine -------------------------------------------------------------------
    // Text goes to and from it on named channels (wasm/wui-in-page-channel.h). These
    // globals have to be there before it starts; it replaces __qoreWuiSend with its own.
    const receivers = new Map();                    // channel -> function (text)
    window.__qoreApp = "wui";
    window.__qoreWuiPending = [];
    window.__qoreWuiSend = (text, channel) => window.__qoreWuiPending.push([text, channel]);
    window.__qoreWuiOnFrame = (text, channel) => {
        const receive = receivers.get(channel);
        if (receive) receive(text);
    };

    let runs = 0, answered = null;
    receivers.set("control", (text) => {
        const answer = JSON.parse(text);
        if (answer.run === runs) answered(answer.error);
    });
    // Resolves to what is wrong with the document, "" for nothing. An order that a later
    // one has overtaken is never answered.
    function order(run, files, app, panes) {
        return new Promise((resolve) => {
            answered = resolve;
            window.__qoreWuiSend(JSON.stringify({ run, files, app, panes }), "control");
        });
    }

    function script(url) {
        return new Promise((resolve, reject) => {
            const s = document.createElement("script");
            s.src = url;
            s.onload = resolve;
            s.onerror = () => reject(new Error(url + " did not load"));
            document.head.append(s);
        });
    }
    let stopped = false;                            // for good, only a reload helps
    function broken(why) {
        stopped = true;
        state("error", "The engine does not run: " + why + ". Reload the page to try again.");
    }
    async function startEngine() {
        await Promise.all([script("qorejs.js" + VERSION), script("qtloader.js" + VERSION)]);
        await qtLoad({
            locateFile: (name) => name + VERSION,
            preRun: [(module) => fakeDevice(module.FS)],
            qt: { entryFunction: window.qorejs_entry, containerElements: [],
                  onExit: (e) => broken(e.text || "it ended with code " + e.code) }
        });
    }

    // --- the pane ---------------------------------------------------------------------
    let pane = null;                                // { frame, port, channel }

    function closePane() {
        if (!pane) return;
        receivers.delete(pane.channel);
        pane.port.close();
        pane.frame.remove();
        pane = null;
    }

    // Resolves when the pane listens.
    function openPane(channel, files) {
        closePane();
        const { port1: port, port2: far } = new MessageChannel();
        const frame = document.createElement("iframe");
        frame.title = "The running example";
        frame.sandbox = "allow-scripts allow-forms";
        frame.allow = "clipboard-write *";
        frame.src = "pane.html" + VERSION;
        pane = { frame, port, channel };
        receivers.set(channel, (text) => port.postMessage({ frame: text }));
        return new Promise((resolve) => {
            port.onmessage = ({ data }) => {
                if (data.frame !== undefined) window.__qoreWuiSend(data.frame, channel);
                else if (data.address !== undefined) {
                    $("address").textContent = data.address;
                    $("back").disabled = !data.back;
                    $("forward").disabled = !data.forward;
                } else if (data.status === "connected") resolve();
                else if (data.status === "open" && !stopped) state("running");
            };
            frame.onload = () => {
                frame.onload = null;
                frame.contentWindow.postMessage({ files }, "*", [far]);
            };
            $("pane").append(frame);
        });
    }

    // --- one example ------------------------------------------------------------------
    const loaded = new Map();                       // file -> Promise of its text

    function textOf(file) {
        if (!loaded.has(file))
            loaded.set(file, fetch("ex/" + file + VERSION).then((r) => {
                if (!r.ok) throw new Error(file + " did not load (" + r.status + ")");
                return r.text();
            }).catch((e) => {
                loaded.delete(file);
                throw e;
            }));
        return loaded.get(file);
    }

    function showFile(example, texts, file) {
        $("text").textContent = texts[file];
        $("text").scrollTop = $("text").scrollLeft = 0;
        $("files").replaceChildren(...example.files.map((name) => {
            const b = document.createElement("button");
            b.type = "button";
            b.textContent = name;
            b.setAttribute("role", "tab");
            b.setAttribute("aria-selected", String(name === file));
            b.onclick = () => showFile(example, texts, name);
            return b;
        }));
    }

    async function show(example, restart) {
        const run = ++runs;
        if (!stopped) state("loading", engineUp ? "" : "Loading the engine…");
        for (const link of $("examples").children)
            link.setAttribute("aria-current", String(link.hash === "#" + example.name));
        $("about").textContent = example.about;
        $("command").textContent =
            "qorejs --serve-web examples/wui/" + example.files[0] + " --web-root examples/wui/web";
        try {
            const texts = {};
            await Promise.all(example.files.map(async (file) => { texts[file] = await textOf(file); }));
            if (run !== runs) return;
            if (!restart) showFile(example, texts, example.files[0]);
            if (stopped) return;
            const channel = "pane" + run;
            await openPane(channel, texts);
            if (run !== runs) return;
            const error = await order(run, texts, example.files[0], [channel]);
            if (error) {
                closePane();
                state("error", error);
            }
        } catch (e) {
            if (run === runs) state("error", e.message);
        }
    }

    // --- start ------------------------------------------------------------------------
    const chosen = () => EXAMPLES.find((e) => "#" + e.name === location.hash) || EXAMPLES[0];
    let engineUp = false;

    $("examples").append(...EXAMPLES.map((example) => {
        const link = document.createElement("a");
        link.href = "#" + example.name;
        link.textContent = example.title;
        return link;
    }));
    $("restart").onclick = () => show(chosen(), true);
    $("back").onclick = () => pane && pane.port.postMessage({ go: -1 });
    $("forward").onclick = () => pane && pane.port.postMessage({ go: 1 });
    addEventListener("hashchange", () => show(chosen(), false));

    show(chosen(), false);
    startEngine().then(() => { engineUp = true; }, (e) => broken(e.message));
})();
