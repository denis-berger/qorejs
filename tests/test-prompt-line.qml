// lib/prompt-line.js: the columns of the candidates, and Up and Down in the history.
import QtQml
import "../lib/prompt-line.js" as PromptLine

QtObject {
    id: root

    property var history: []
    property int histIdx: -1
    property string draft: ""
    property int failed: 0

    property QtObject input: QtObject {
        property string text: ""
        property int cursorPosition: 0
    }

    function equal(got, want, what) {
        if (got === want) return;
        failed++;
        console.error("FAIL", what + ": got", JSON.stringify(got), "want", JSON.stringify(want));
    }

    Component.onCompleted: {
        equal(PromptLine.columns([], 80), "", "no words");
        equal(PromptLine.columns(["a", "bb", "c"], 80), "a  bb  c", "one row");
        equal(PromptLine.columns(["a", "bbbb", "cc", "d", "e"], 9), "a   bbbb\ncc  d\ne   ", "two columns");
        equal(PromptLine.columns(["abcdef", "gh"], 4), "abcdef\ngh", "a word wider than the terminal");

        input.text = "new";
        PromptLine.older(root, input);
        equal(input.text, "new", "no history");
        history = ["one", "three"];
        PromptLine.older(root, input);
        equal(input.text + input.cursorPosition, "three5", "the last one, with the cursor behind it");
        PromptLine.older(root, input);
        PromptLine.older(root, input);
        equal(input.text, "one", "it stays at the oldest");
        PromptLine.newer(root, input);
        PromptLine.newer(root, input);
        equal(input.text + histIdx, "new-1", "back to the new line");
        PromptLine.newer(root, input);
        equal(input.text, "new", "nothing is newer");
        done.start();
    }

    property Timer done: Timer { interval: 0; onTriggered: Qt.exit(root.failed ? 1 : 0) }
}
