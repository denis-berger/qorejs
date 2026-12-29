// What the prompts of the REPL (app/qorejs/repl-tui.qml) and of a CLI (lib/cli-tui.qml) have in
// common. `prompt` has the properties `history` (the oldest first), `histIdx` (-1: a new line)
// and `draft`, the new line while an older one is shown; `input` is its Input.
.pragma library

function show(input, text)
{
    input.text = text;
    input.cursorPosition = text.length;
}

function older(prompt, input)
{
    if (prompt.history.length === 0) return;
    if (prompt.histIdx === -1) {
        prompt.draft = input.text;
        prompt.histIdx = prompt.history.length - 1;
    } else if (prompt.histIdx > 0) {
        prompt.histIdx--;
    }
    show(input, prompt.history[prompt.histIdx]);
}

function newer(prompt, input)
{
    if (prompt.histIdx === -1) return;
    prompt.histIdx = prompt.histIdx < prompt.history.length - 1 ? prompt.histIdx + 1 : -1;
    show(input, prompt.histIdx === -1 ? prompt.draft : prompt.history[prompt.histIdx]);
}

// Like `ls`: row by row, in as many columns as fit, each as wide as its widest word. One column
// when a word is wider than the terminal.
function columns(words, width)
{
    var gap = 2, widths = [], total = 0;
    var count = Math.min(words.length, Math.floor((width + gap) / (1 + gap)));
    for (; count >= 1; --count) {
        widths = words.slice(0, count).map(function () { return 0; });
        words.forEach(function (word, i) {
            widths[i % count] = Math.max(widths[i % count], word.length);
        });
        total = widths.reduce(function (sum, w) { return sum + gap + w; }, -gap);
        if (total <= width || count === 1) break;
    }
    return words.map(function (word, i) {
        var column = i % count;
        if (column < count - 1) return word + " ".repeat(widths[column] + gap - word.length);
        return i < words.length - 1 ? word + "\n" : word;
    }).join("");
}
