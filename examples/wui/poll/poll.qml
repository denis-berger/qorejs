// The poll: ONE instance for all browsers (--shared-state). They have its properties as they
// are now, can call its functions and hear its signals. What starts with `_` stays in here.
import QtQml

QtObject {
    readonly property string question: "Where do we go for lunch?"
    property int total: 0
    signal changed()

    readonly property var _answers: ["Pizza", "Noodles", "Salad"]
    property var _votes: ({})           // who -> which answer

    function results() {
        return _answers.map(answer => {
            var names = Object.keys(_votes).filter(name => _votes[name] === answer);
            return { answer: answer, names: names, share: total ? names.length / total : 0 };
        });
    }
    // One vote for each: the next one replaces it.
    function vote(user, answer) {
        if (!_answers.includes(answer)) throw new Error("There is no answer " + answer + ".");
        _votes[user] = answer;
        total = Object.keys(_votes).length;
        changed();
    }
}
