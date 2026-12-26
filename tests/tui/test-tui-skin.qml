import QtQml
import Tui as Tui
import TuiQml as Q

// v0.11 Tier-2 step 5: the Skin object (widget-name -> Component map + base
// chain) and TuiItem's tree-walk resolveSkin(). Pure resolution logic — no
// Screen, no PTY. Proves: resolve() returns the mapped Component and
// createObject yields the expected impl; base-chain fallback; unmapped -> null;
// tree-walk finds the nearest skinned ancestor (nearest wins); no-skin -> null;
// and the default skin resolves every widget name.
QtObject {
    id: root
    function fail(msg) { console.log("FAIL:", msg); exit(1); }
    function ok(cond, msg) { if (!cond) fail(msg); }

    // A base skin: maps Button (to a marked C++ Button) and Label.
    property Tui.Skin base: Tui.Skin {
        name: "base"
        components: ({ "Button": btnC, "Label": lblC })
        property Component btnC: Component { Tui.Button { objectName: "btnImpl" } }
        property Component lblC: Component { Tui.Label  { objectName: "lblImpl" } }
    }

    // A derived skin: overrides Label, inherits Button from `base`.
    property Tui.Skin derived: Tui.Skin {
        base: root.base
        components: ({ "Label": lblC })
        property Component lblC: Component { Tui.Label { objectName: "derivedLbl" } }
    }

    // Item tree: outer carries `derived`; inner overrides with its own skin;
    // leaf under inner; `lonely` has no skin anywhere in its chain.
    property Tui.Item outer: Tui.Item {
        skin: root.derived
        Tui.Item {
            id: inner
            skin: Tui.Skin {
                components: ({ "Button": bC })
                property Component bC: Component { Tui.Button { objectName: "innerBtn" } }
            }
            Tui.Item { id: leaf }
        }
        Tui.Item { id: sibling }   // under outer, no own skin
    }
    property Tui.Item lonely: Tui.Item {}

    property Q.DefaultSkin def: Q.DefaultSkin {}

    Component.onCompleted: {
        // --- resolve() returns the mapped Component; createObject -> impl ---
        var bc = base.resolve("Button");
        ok(bc !== null, "base.resolve(Button) non-null");
        var b = bc.createObject(null);
        ok(b !== null && b.objectName === "btnImpl", "Button component is the mapped impl");

        // --- base-chain fallback: Label overridden, Button inherited ---
        var dl = derived.resolve("Label").createObject(null);
        ok(dl.objectName === "derivedLbl", "derived Label overrides base");
        var db = derived.resolve("Button");
        ok(db !== null && db.createObject(null).objectName === "btnImpl",
           "derived inherits Button from base");

        // --- unmapped name -> null (through the whole chain) ---
        ok(derived.resolve("Nope") === null, "unmapped name resolves null");

        // --- tree-walk: leaf finds nearest skinned ancestor (inner wins) ---
        var lb = leaf.resolveSkin("Button");
        ok(lb !== null && lb.createObject(null).objectName === "innerBtn",
           "leaf resolves Button via nearest ancestor (inner)");
        // inner has no Label mapping; resolveSkin returns nearest skin's
        // resolve(), which does NOT fall through to a further-up item's skin.
        ok(leaf.resolveSkin("Label") === null,
           "nearest-skin lookup does not fall through to outer item's skin");
        // sibling (under outer, no own skin) resolves via outer's `derived`.
        ok(sibling.resolveSkin("Label").createObject(null).objectName === "derivedLbl",
           "sibling resolves via outer's skin");

        // --- no skin in scope -> null ---
        ok(lonely.resolveSkin("Button") === null, "no-skin item resolves null");

        // --- the default skin resolves every widget name ---
        var names = ["Label","Button","Checkbox","Input","TextEdit","Progress",
                     "Spinner","List","SelectionList","Table","Tree","RadioButton"];
        for (var i = 0; i < names.length; ++i)
            ok(def.resolve(names[i]) !== null, "DefaultSkin resolves " + names[i]);
        ok(def.resolve("Bogus") === null, "DefaultSkin unmapped -> null");

        console.log("OK: tui skin");
        exit(0);
    }
}
