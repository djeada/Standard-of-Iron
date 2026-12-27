pragma Singleton
import QtQuick 2.15
import StandardOfIron.Core 1.0 as Core

// Everything the interface says is written in ink, on a limewashed wall or on a slip of
// parchment; only what stands over the open field is written in limewash.
QtObject {
    id: root

    readonly property bool highContrast: A11y.highContrast

    // The palette lives in Core.Theme (ui/theme.h), shared with the editor
    // tools; this file adds the high-contrast and colour-vision variants.
    readonly property color parchment: highContrast ? "#fff3cf" : Core.Theme.parchment
    readonly property string parchmentTexture: "qrc:/assets/visuals/ui/parchment.png"

    // Iron-gall ink, the same thinned, and what is left of it where a thing is not to be had.
    readonly property color ink: highContrast ? "#000000" : Core.Theme.ink
    readonly property color inkMuted: highContrast ? "#1a1a1a" : Core.Theme.inkMuted
    readonly property color inkFaint: highContrast ? "#4a4a4a" : "#5f4a32"
    // The red the Romans painted into the letters of an inscription, for whatever heads a
    // passage or wants to be noticed.
    readonly property color rubric: highContrast ? "#5a0000" : Core.Theme.rubric
    readonly property color focus: ink

    readonly property color success: highContrast ? "#003a10" : A11y.redGreenImpaired ? "#0c4166" : "#23400f"
    readonly property color danger: A11y.redGreenImpaired && !highContrast ? "#6a2c00" : rubric
    readonly property color warning: highContrast ? "#5a2d00" : A11y.blueYellowImpaired ? "#6d1d46" : "#5c3005"

    // Words over the open field and on a stroke of the brush, and the dark line that sets
    // them off from the field.
    readonly property color limewash: Core.Theme.limewash
    // The same a little thinner, for what comes second.
    readonly property color limewashMuted: highContrast ? limewash : "#d8c9aa"
    readonly property color limewashEdge: Core.Theme.limewashEdge
    // Said over the field, a thing gained and a thing going wrong.
    readonly property color limewashGood: highContrast ? "#7ee39a" : A11y.redGreenImpaired ? "#56b4e9" : "#9ddaab"
    readonly property color limewashBad: highContrast ? "#ff6767" : A11y.redGreenImpaired ? "#ff8c42" : "#ff8674"
    readonly property color ochre: "#ffdb8c"

    // The red of the brush: an order, and the mark on what is picked.
    readonly property color pigment: highContrast ? "#5a0000" : A11y.blueYellowImpaired ? "#6b2f86" : Core.Theme.selection
    readonly property color picked: highContrast ? "#ffd27a" : Qt.alpha(pigment, 0.18)
    // A thin wash of ink, for a place to write in and for what the pointer is on.
    readonly property color wash: Qt.alpha(ink, 0.08)
    readonly property color washLit: Qt.alpha(ink, 0.16)
    readonly property color line: highContrast ? ink : Qt.alpha(ink, 0.42)
    readonly property color lineFaint: highContrast ? ink : Qt.alpha(ink, 0.2)

    // Behind a page there is the night, and under a slip its shadow.
    readonly property color night: highContrast ? "#050505" : Core.Theme.backgroundDeep

    function rowColor(selected, hovered) {
        return selected ? root.picked : hovered ? root.washLit : Qt.alpha(root.picked, 0);
    }

    function statusColor(status) {
        switch (status) {
        case "success":
        case "complete":
            return root.success;
        case "danger":
        case "failed":
            return root.danger;
        case "warning":
            return root.warning;
        case "selected":
            return root.pigment;
        case "disabled":
            return root.inkFaint;
        default:
            return root.rubric;
        }
    }
}
