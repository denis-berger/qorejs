// The colours of the source: highlight(text, file) cuts it into [kind, text], and together the
// pieces are the text again. `kind` is a class of site.css, or "" for the colour of the page.
//
// It looks at words and what is next to them, no more, and is wrong here and there. The text may
// come from a link, before anybody has looked at it. So nothing in here takes longer than the
// text is long: what has no end ends with the line or the text, all other looks ahead are short.
const highlight = (function () {
    "use strict";

    const KEYWORDS = new Set(("as async await break case catch class component const continue default delete do else enum " +
        "export extends false finally for function if import in instanceof let new null of pragma property readonly required " +
        "return signal static super switch this throw true try typeof undefined var void while yield").split(" "));
    const COMMENT = "\\/\\*[\\s\\S]*?(?:\\*\\/|$)";
    const STRING = "\"(?:\\\\[\\s\\S]|[^\"\\\\\\n])*\"?|'(?:\\\\[\\s\\S]|[^'\\\\\\n])*'?";
    // A declaration ends with ";" or "}", a selector such as a:hover with "{".
    const DECLARES = "[^{};]{0,200}[;}]";

    // The groups are the kinds; `word` and `slash` are decided below.
    const SCRIPT = new RegExp("(?<comment>\\/\\/[^\\n]*|" + COMMENT + ")|(?<string>" + STRING + "|`(?:\\\\[\\s\\S]|[^`\\\\])*`?)|" +
        "(?<number>\\d[\\w.]*)|(?<word>[\\p{L}_$][\\p{L}\\d_$]*)|(?<slash>\\/)", "gu");
    const STYLE = new RegExp("(?<comment>" + COMMENT + ")|(?<string>" + STRING + ")|(?<keyword>[@!][a-z-]+)|" +
        "(?<number>#[\\da-fA-F]{3,8}(?![\\w-])(?=" + DECLARES + ")|[+-]?\\d*\\.?\\d+(?:%|[a-z]+)?)|" +
        "(?<property>[\\w-]+(?=\\s{0,9}:" + DECLARES + "))|(?<other>[\\w-]+)", "g");
    const REGEXP = /\/(?:\\.|\[(?:\\.|[^\]\\\n]){0,200}\]|[^/\\[\n]){1,500}\/[a-z]*/y;

    function kindOf(word, before, after, last) {
        if (after === ":" && word !== "default") return "property";         // `a ? b : c` has a space there
        if (before !== "." && KEYWORDS.has(word)) return "keyword";
        if (last === "property" || /^\p{Lu}/u.test(word)) return "type";        // property int clicks
        return "";
    }
    // Behind a value it is a division.
    function startsRegExp(text, at, last) {
        while (at > 0 && /\s/.test(text[at - 1])) at--;
        return at === 0 || "=(,:[!&|?{};+>".includes(text[at - 1]) || (last === "return" && text.endsWith("return", at));
    }

    return function (text, file) {
        const pieces = [], tokens = file.endsWith(".css") ? STYLE : SCRIPT;
        let done = 0, last = "";
        function add(kind, end) {
            if (end > done) pieces.push([kind, text.slice(done, end)]);
            done = end;
        }
        tokens.lastIndex = 0;
        for (let m; (m = tokens.exec(text)); ) {
            let end = tokens.lastIndex, kind = Object.keys(m.groups).find((name) => m.groups[name] !== undefined);
            if (kind === "word") {
                kind = kindOf(m[0], text[m.index - 1], text[end], last);
                last = m[0];
            } else if (kind === "slash") {
                REGEXP.lastIndex = m.index;
                if (!startsRegExp(text, m.index, last) || !REGEXP.test(text)) continue;
                tokens.lastIndex = end = REGEXP.lastIndex;
                kind = "string";
            }
            if (!kind || kind === "other") continue;
            add("", m.index);
            add(kind, end);
        }
        add("", text.length);
        return pieces;
    };
})();
