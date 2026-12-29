// The skin with all looks of this module. Tui is imported as T, since it has widgets of the same names.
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
        "Table":         tableComp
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
}
