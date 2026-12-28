// A form for the settings of a device. The device has what is saved and says what is wrong;
// the page has only what was changed in it.
//
//   qorejs --serve-web examples/wui/settings/app.qml --web-root examples/wui/settings/web \
//          --shared-state examples/wui/settings/settings.qml
//
// Open it in two windows: what one of them saves, the other shows, except in a field that was
// changed there.
import QtQml
import Wui
import State

Page {
    id: page
    title: "Settings of " + settings.name
    stylesheets: ["settings.css"]

    property var changes: ({})          // { name of the setting: value }, not saved yet
    property var wrong: ({})            // { name of the setting: why }, from the device
    readonly property int count: Object.keys(changes).length

    function shown(key) { return key in changes ? changes[key] : settings[key] }
    function change(key, value) {
        if (String(value) === String(shown(key))) return;
        var next = Object.assign({}, changes);
        if (String(value) === String(settings[key])) delete next[key];      // as it was
        else next[key] = value;
        changes = next;
    }
    // Nobody wants to hear of a mistake while still typing. But once there is one, it goes
    // away as soon as it is corrected, in whichever field that happens.
    onChangesChanged: if (Object.keys(wrong).length) settings.check(changes).then(found => page.wrong = found)

    function save() {
        var sent = changes;
        settings.save(sent).then(found => {
            page.wrong = found;
            if (Object.keys(found).length)
                return [nameField, intervalField, addressField, gatewayField].find(field => field.error).edit();
            var rest = {};              // what was typed since
            for (var key in changes) if (changes[key] !== sent[key]) rest[key] = changes[key];
            page.changes = rest;
        });
    }

    Settings { id: settings }

    Main {
        H1 { text: page.title }
        Form {
            onSubmitted: page.save()

            Field {
                id: nameField
                name: "name"; label: "Name"; value: page.shown("name"); error: page.wrong.name || ""
                onEdited: (text) => page.change("name", text)
            }
            Field {
                id: intervalField
                name: "interval"; label: "Minutes between two reports"; keyboard: "numeric"
                value: page.shown("interval"); error: page.wrong.interval || ""
                onEdited: (text) => page.change("interval", text)
            }
            Label {
                classes: ["check"]
                Input {
                    type: Input.Checkbox
                    attrs: ({ id: "dhcp" })
                    checked: page.shown("dhcp")
                    onCheckedChanged: page.change("dhcp", checked)
                }
                Span { text: "Get the address from the network (DHCP)" }
            }
            // Off for the browser, and what it sends for these fields is refused.
            Fieldset {
                disabled: page.shown("dhcp")
                Legend { text: "Fixed address" }
                Field {
                    id: addressField
                    name: "address"; label: "Address"; keyboard: "decimal"
                    value: page.shown("address"); error: page.wrong.address || ""
                    onEdited: (text) => page.change("address", text)
                }
                Div {
                    classes: ["field"]
                    Label { htmlFor: "mask"; text: "Network mask" }
                    Select {
                        attrs: ({ id: "mask" })
                        value: page.shown("mask")
                        onValueChanged: page.change("mask", value)
                        Option { value: "255.255.255.0"; text: "255.255.255.0" }
                        Option { value: "255.255.0.0"; text: "255.255.0.0" }
                        Option { value: "255.0.0.0"; text: "255.0.0.0" }
                    }
                }
                Field {
                    id: gatewayField
                    name: "gateway"; label: "Gateway"; keyboard: "decimal"
                    value: page.shown("gateway"); error: page.wrong.gateway || ""
                    onEdited: (text) => page.change("gateway", text)
                }
            }
            Div {
                classes: ["actions"]
                Button { classes: ["main"]; text: "Save"; disabled: page.count === 0 || settings.restarting }
                Button { text: "Discard"; disabled: page.count === 0; onClicked: page.changes = {} }
                Span {
                    attrs: ({ role: "status" })
                    text: settings.restarting ? "Saved. The network restarts."
                        : page.count === 0 ? "" : page.count === 1 ? "1 change" : page.count + " changes"
                }
            }
        }
    }
}
