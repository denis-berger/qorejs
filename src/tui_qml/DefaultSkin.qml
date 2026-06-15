// The default skin: every widget name -> its pure-QML implementation (the
// sibling types of this module). A `Tui.Skin` whose `components` map drives the
// per-document and per-subtree resolvers (later steps). Pointing an entry at a
// `Tui.*` (C++) type instead is the per-widget perf escape hatch.
//
// Skin comes from the Tui URI (qualified as T to avoid clashing with the C++
// widget types Tui also exports); the widget types referenced below are this
// module's own (TuiQml) siblings, resolved implicitly. Component is a built-in.
import QtQml
import Tui as T

T.Skin {
    name: "default"

    components: ({
        "Label":    labelComp,
        "Button":   buttonComp,
        "Checkbox": checkboxComp,
        "Input":    inputComp,
        "TextEdit": textEditComp,
        "Progress": progressComp,
        "Spinner":  spinnerComp,
        "List":          listComp,
        "SelectionList": selectionListComp,
        "Tree":          treeComp,
        "RadioButton":   radioButtonComp,
        "Table":         tableComp,
        "Hbox":          hboxComp,
        "Vbox":          vboxComp,
        "Stack":         stackComp
    })

    property Component labelComp:    Component { Label {} }
    property Component buttonComp:   Component { Button {} }
    property Component checkboxComp: Component { Checkbox {} }
    property Component inputComp:    Component { Input {} }
    property Component textEditComp: Component { TextEdit {} }
    property Component progressComp: Component { Progress {} }
    property Component spinnerComp:  Component { Spinner {} }
    property Component listComp:     Component { List {} }
    property Component selectionListComp: Component { SelectionList {} }
    property Component treeComp:     Component { Tree {} }
    property Component radioButtonComp:   Component { RadioButton {} }
    property Component tableComp:    Component { Table {} }
    property Component hboxComp:     Component { Hbox {} }
    property Component vboxComp:     Component { Vbox {} }
    property Component stackComp:    Component { Stack {} }
}
