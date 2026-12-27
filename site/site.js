// The page around the examples (plans/034-wui-github-pages.md): it starts the engine once,
// hands it the files of a document and connects the engine with the pane that shows it.
//
//   #todo         an example
//   #doc=...      a document somebody made here (share.js)
//
// An example as it is runs by itself. A changed one, and one from a link, waits for Run:
// an endless loop in it would block the page again with every reload, and what a stranger
// wrote is the visitor's decision.
//
// <html data-state> is "loading", "running", "waiting" or "error" (site.css, the tests).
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
    const LINK = "#doc=";
    // Everything the page loads is of its own version (fill.cmake), whatever a browser
    // has kept of an earlier one.
    const VERSION = new URL(document.currentScript.src).search;
    const $ = (id) => document.getElementById(id);

    function state(name, text) {
        document.documentElement.dataset.state = name;
        $("status").textContent = name === "loading" || name === "waiting" ? text : "";
        $("error").replaceChildren(...(name === "error" ? withPlaces(text) : []));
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

    let turn = 0;                                   // of show() and run(): the last one counts
    let answered = null;
    receivers.set("control", (text) => {
        const answer = JSON.parse(text);
        if (answer.run === turn) answered(answer.error);
    });
    // Resolves to what is wrong with the document, "" for nothing. An order that a later
    // one has overtaken is never answered. No panes: whatever runs has to end.
    function order(files, app, panes) {
        return new Promise((resolve) => {
            answered = resolve;
            window.__qoreWuiSend(JSON.stringify({ run: turn, files, app, panes }), "control");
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
    let engine = "starting";                        // "up", or "gone" until a reload
    function broken(why) {
        engine = "gone";
        state("error", "The engine does not run: " + why + ". Reload the page to try again.");
    }
    async function startEngine() {
        await Promise.all([script("qorejs.js" + VERSION), script("qtloader.js" + VERSION)]);
        await qtLoad({
            locateFile: (name) => name + VERSION,
            preRun: [(module) => fakeDevice(module.FS)],
            print: (text) => { console.log(text); output(text); },
            printErr: (text) => { console.warn(text); output(text); },
            qt: { entryFunction: window.qorejs_entry, containerElements: [],
                  onExit: (e) => broken(e.text || "it ended with code " + e.code) }
        });
        if (engine === "starting") engine = "up";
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
                else if (data.output !== undefined) output(String(data.output));
                else if (data.address !== undefined) {
                    $("address").textContent = data.address;
                    $("back").disabled = !data.back;
                    $("forward").disabled = !data.forward;
                } else if (data.status === "connected") resolve();
                else if (data.status === "open" && engine !== "gone") state("running");
            };
            frame.onload = () => {
                frame.onload = null;
                frame.contentWindow.postMessage({ files }, "*", [far]);
            };
            $("pane").append(frame);
        });
    }

    // --- what the document prints, and places in it ------------------------------------
    // "todo.qml:3" in a message is a button that goes there.
    function withPlaces(text) {
        const inMemory = /qrc:\/qore-memory\/\d+\//g;       // where the engine has the files
        return text.replace(inMemory, "").split(/([\w.-]+\.(?:qml|js|css):\d+)/).map((part, i) => {
            const [file, line] = part.split(":");
            if (i % 2 === 0 || !shown || !shown.texts.has(file)) return part;
            const b = document.createElement("button");
            b.type = "button";
            b.textContent = part;
            b.onclick = () => goTo(file, Number(line));
            return b;
        });
    }
    function goTo(file, line) {
        showFile(file);
        const area = $("text"), before = area.value.split("\n").slice(0, line - 1);
        const start = before.reduce((sum, l) => sum + l.length + 1, 0), end = area.value.indexOf("\n", start);
        area.focus();
        area.setSelectionRange(start, end < 0 ? area.value.length : end);
        area.scrollTop = (line - 4) * parseFloat(getComputedStyle(area).lineHeight);
        area.scrollLeft = 0;
    }

    function output(text) {
        const area = $("output"), atEnd = area.scrollHeight - area.scrollTop - area.clientHeight < 8;
        const line = document.createElement("div");
        line.append(...withPlaces(text.length > 2000 ? text.slice(0, 2000) + "…" : text));
        area.append(line);
        if (area.children.length > 200) area.firstChild.remove();
        if (atEnd) area.scrollTop = area.scrollHeight;
    }

    // --- the source --------------------------------------------------------------------
    // The document on the page: { key, base, about, command, waits, original, texts, file }.
    // original and texts are Maps, file name -> text, as it came and as it is now. For
    // key and base see share.js; `waits` is why it does not run by itself, or "".
    let shown = null;

    const changed = () => [...shown.texts].some(([file, text]) => text !== shown.original.get(file));

    function showFile(file) {
        if (shown.file !== file) {
            shown.file = file;
            $("text").value = shown.texts.get(file);
            $("text").scrollTop = $("text").scrollLeft = 0;
            $("text").setAttribute("aria-label", "Source of " + file);
        }
        $("files").replaceChildren(...[...shown.texts.keys()].map((name) => {
            const b = document.createElement("button");
            b.type = "button";
            b.textContent = name;
            b.setAttribute("role", "tab");
            b.setAttribute("aria-selected", String(name === file));
            b.onclick = () => showFile(name);
            return b;
        }));
        $("reset").hidden = !changed();
    }

    function edited() {
        shown.texts.set(shown.file, $("text").value);
        $("reset").hidden = !changed();
        // Kept at once: a document that never ends takes the page with it.
        if (changed()) save(shown.key, shown.texts, shown.base);
        else forget(shown.key);
    }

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

    async function documentOf(hash) {
        if (hash.startsWith(LINK)) {
            const base = hash.slice(LINK.length);
            return { key: "link", base, original: await unpackLink(base), command: "",
                     about: "A document from a link. Anybody can make one, so look at the source first if you do not know where the link comes from.",
                     waits: "This document came with the link. Press Run to start it." };
        }
        const example = EXAMPLES.find((e) => "#" + e.name === hash) || EXAMPLES[0];
        const texts = await Promise.all(example.files.map(textOf));
        return { key: example.name, base: "", about: example.about, waits: "",
                 command: "qorejs --serve-web examples/wui/" + example.files[0] + " --web-root examples/wui/web",
                 original: new Map(example.files.map((file, i) => [file, texts[i]])) };
    }

    async function show() {
        const mine = ++turn;
        closePane();
        order({}, "", []);
        $("output").replaceChildren();
        $("address").textContent = "";
        $("back").disabled = $("forward").disabled = true;
        if (engine !== "gone") state("loading", "");
        const fromLink = location.hash.startsWith(LINK);
        const current = EXAMPLES.find((e) => "#" + e.name === location.hash) || EXAMPLES[0];
        for (const link of $("examples").children)
            link.setAttribute("aria-current", String(!fromLink && link.hash === "#" + current.name));
        let doc, error = "";
        try { doc = await documentOf(location.hash); } catch (e) { error = e.message; }
        if (mine !== turn) return;
        shown = doc || null;
        document.documentElement.toggleAttribute("data-empty", !shown);
        $("about").textContent = shown ? shown.about : "";
        $("command").textContent = shown ? shown.command : "";
        $("real").hidden = !shown || !shown.command;
        if (!shown) return state("error", error);
        shown.texts = load(shown.key, shown.base) || new Map(shown.original);
        showFile([...shown.texts.keys()][0]);
        if (engine === "gone") return;
        if (changed()) state("waiting", "Your changes from last time are still here. Press Run to start them, or Reset for the original.");
        else if (shown.waits) state("waiting", shown.waits);
        else run();
    }

    async function run() {
        if (!shown || engine === "gone") return;
        const mine = ++turn, files = Object.fromEntries(shown.texts), app = [...shown.texts.keys()][0];
        $("output").replaceChildren();
        state("loading", engine === "up" ? "" : "Loading the engine…");
        await openPane("pane" + mine, files);
        if (mine !== turn) return;
        const error = await order(files, app, ["pane" + mine]);
        if (!error) return;
        closePane();
        state("error", error);
    }

    // --- start --------------------------------------------------------------------------
    let note = null;
    function copied(text) {
        clearTimeout(note);
        $("copy").textContent = text;
        note = setTimeout(() => { $("copy").textContent = "Copy link"; }, 3000);
    }
    async function copyLink() {
        const url = new URL(location.href);
        url.hash = changed() || shown.waits ? LINK + await packLink(shown.texts) : shown.key;
        try {
            await navigator.clipboard.writeText(url.href);
            copied("Copied");
        } catch (e) {
            history.replaceState(null, "", url);
            copied("It is in the address bar");
        }
    }

    $("examples").append(...EXAMPLES.map((example) => {
        const link = document.createElement("a");
        link.href = "#" + example.name;
        link.textContent = example.title;
        return link;
    }));
    $("text").oninput = edited;
    $("text").onkeydown = (e) => {
        if (e.key !== "Enter" || !(e.ctrlKey || e.metaKey)) return;
        e.preventDefault();
        run();
    };
    $("run").onclick = () => {
        run();
        $("result").scrollIntoView({ block: "nearest" });       // it is above on a phone
    };
    $("reset").onclick = () => {
        forget(shown.key);
        show();
    };
    $("copy").onclick = copyLink;
    $("back").onclick = () => pane && pane.port.postMessage({ go: -1 });
    $("forward").onclick = () => pane && pane.port.postMessage({ go: 1 });
    addEventListener("hashchange", show);

    show();
    startEngine().catch((e) => broken(e.message));
})();
