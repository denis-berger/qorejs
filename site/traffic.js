// What engine and browser send each other, below the pane that shows a document. With a
// server these are the messages on its WebSocket; here they stay in the page.
//
//   const traffic = makeTraffic(details);      the <details class="traffic"> of a pane
//   traffic.down(text)                         a message for the browser
//   traffic.up(text)                           one from it
//
// The first line has the bytes: of the start, up to the message `ready`, and of what came
// after it. Open, there is a line for each message, which itself opens to show the message
// as it is (docs/wui/spec.md §2). A sign of life (`ping`, `pong`) is not counted: it comes
// from a quiet page, and would look like the answer to something.
//
// The panes open and close it together, and the next ones begin as the last ones were.
const makeTraffic = (function () {
    "use strict";
    const KEPT = 500;                       // messages; a dashboard sends some every second
    const PAUSE = 150;                      // ms without one: what follows has another reason
    let open = false;

    const bytesOf = (text) => new TextEncoder().encode(text).length;
    const sizeOf = (bytes) => bytes < 1000 ? bytes + " B" : (bytes / 1000).toFixed(1) + " KB";
    const say = (value) => {
        const text = JSON.stringify(value);
        return text === undefined ? "" : text.length > 200 ? text.slice(0, 200) + "…" : text;
    };

    // An element by its tag and what tells it from others: "input#name", "span.count".
    function labelOf({ tag, props = {} }) {
        const id = props.attrs && props.attrs.id, [first] = props.classes || [];
        return tag + (id ? "#" + id : first ? "." + first : "");
    }

    // `of` is the label of an element.
    const WORDS = {
        schema: () => "which elements and properties there are",
        reset: () => "the document begins",
        ready: () => "the document is complete",
        ins: (m, of) => {
            const { text, html } = m.props || {}, content = text === undefined ? html : text;
            return "new " + of + (content === undefined ? "" : ": " + say(content));
        },
        rm: (m, of) => of + " is gone",
        mv: (m, of) => of + " moves to place " + (m.index + 1),
        prop: (m, of) => of + " " + m.name + ": " + say(m.value),
        set: (m, of) => of + " " + m.name + ": " + say(m.value),
        ev: (m, of) => of + " " + m.name + (m.args.length ? ": " + m.args.map(say).join(", ") : ""),
        listen: (m, of) => of + " reports " + (m.listen.join(", ") || "nothing"),
        focus: (m, of) => of + " gets the focus",
        modal: (m, of) => of + (m.show ? " opens" : " closes"),
        push: (m, of) => "for the hook of " + of + ": " + m.name + " " + say(m.data),
        hook: (m, of) => "from the hook of " + of + ": " + m.name + " " + say(m.args),
        nav: (m) => "address: " + m.href,
        loc: (m) => "address: " + m.href
    };

    return function (details) {
        const total = details.querySelector("summary"), list = details.querySelector(".messages");
        const labels = new Map();           // id of an element -> its label
        let messages = [];                  // { arrow, bytes, words, text, paused }
        let start = 0, started = false, up = 0, down = 0, last = 0;

        function count() {
            total.textContent = "Traffic: start " + sizeOf(start) +
                (started ? ", then ↑ " + sizeOf(up) + " ↓ " + sizeOf(down) : "");
        }

        function lineOf(message) {
            const line = document.createElement("details"), short = document.createElement("summary");
            const [arrow, size, words] = [message.arrow, sizeOf(message.bytes), message.words].map((text) => {
                const span = document.createElement("span");
                span.textContent = text;
                return span;
            });
            arrow.title = message.arrow === "↑" ? "From the browser" : "To the browser";
            short.append(arrow, size, words);
            line.classList.toggle("paused", message.paused);
            line.append(short, message.text);
            return line;
        }

        function add(arrow, text) {
            let m, words;
            // What a pane sends may be anything, since its scripts may be anybody's.
            try {
                m = JSON.parse(text);
                if (m.t === "ping" || m.t === "pong") return;
                if (m.t === "ins") labels.set(m.id, labelOf(m));
                words = Object.hasOwn(WORDS, m.t) ? WORDS[m.t](m, labels.get(m.id) || "#" + m.id)
                    : m.t + " " + say(Object.assign({}, m, { t: undefined }));
            } catch (e) { words = text.slice(0, 200); }

            const bytes = bytesOf(text), now = performance.now();
            const message = { arrow, bytes, words, text, paused: messages.length > 0 && now - last > PAUSE };
            last = now;
            if (!started) start += bytes;
            else if (arrow === "↑") up += bytes;
            else down += bytes;
            if (m && m.t === "ready") started = true;
            count();

            messages.push(message);
            if (messages.length > KEPT) messages.shift();
            if (!details.open) return;
            const atEnd = list.scrollHeight - list.scrollTop - list.clientHeight < 8;
            list.append(lineOf(message));
            if (list.children.length > KEPT) list.firstChild.remove();
            if (atEnd) list.scrollTop = list.scrollHeight;
        }

        details.ontoggle = () => {
            open = details.open;
            document.querySelectorAll(".traffic").forEach((other) => { other.open = open; });
            list.replaceChildren(...(open ? messages.map(lineOf) : []));
            list.scrollTop = list.scrollHeight;
        };
        details.querySelector("button").onclick = () => {
            messages = [];
            up = down = 0;
            list.replaceChildren();
            count();
        };
        details.open = open;
        count();
        return { up: (text) => add("↑", text), down: (text) => add("↓", text) };
    };
})();
