import QtQml
import Wui

// A text field with its label, and with room for what is wrong.
Div {
    id: field
    property string name: ""
    property string label: ""
    property string value: ""
    property string error: ""
    property string keyboard: "text"        // of a phone: "numeric", "decimal", ...
    signal edited(string text)
    function edit() { input.focus() }

    classes: ["field"]
    Label { htmlFor: field.name; text: field.label }
    Input {
        id: input
        attrs: ({ id: field.name, inputmode: field.keyboard, autocomplete: "off",
                  "aria-invalid": String(field.error !== ""), "aria-describedby": field.name + "-error" })
        value: field.value
        onValueChanged: field.edited(value)
    }
    P { classes: ["error"]; attrs: ({ id: field.name + "-error" }); text: field.error }
}
