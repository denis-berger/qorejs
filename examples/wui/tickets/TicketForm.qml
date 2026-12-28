import QtQml
import Wui

// Title and text of a ticket. Says what the user wants and saves nothing itself.
Form {
    id: form
    property string heading: ""
    property string body: ""
    property string action: "Save"
    signal saved(string heading, string body)
    signal cancelled()

    // The browser sends what is still in its fields before it says "submitted".
    onSubmitted: saved(headingInput.value, bodyInput.value)

    Label { htmlFor: "heading"; text: "Title" }
    Input { id: headingInput; attrs: ({ id: "heading" }); maxLength: 200; value: form.heading; Component.onCompleted: focus() }
    Label { htmlFor: "body"; text: "Text" }
    Textarea { id: bodyInput; attrs: ({ id: "body", rows: 8 }); value: form.body }
    Div {
        classes: ["actions"]
        Button { classes: ["button"]; text: form.action }
        Button { text: "Cancel"; onClicked: form.cancelled() }
    }
}
