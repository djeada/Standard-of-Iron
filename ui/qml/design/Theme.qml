pragma Singleton
import QtQuick 2.15
import StandardOfIron.Core 1.0 as Core

QtObject {
    id: root

    property string variant: A11y.highContrast ? "highContrast" : "ironAndEmber"

    readonly property bool highContrast: variant === "highContrast"

    // The palette lives in Core.Theme (ui/theme.h), shared with the editor
    // tools; this file only adds the high-contrast and colour-vision variants.
    readonly property color backgroundDeep: highContrast ? "#050505" : Core.Theme.backgroundDeep
    readonly property color backgroundRaised: highContrast ? "#111111" : Core.Theme.backgroundRaised
    readonly property color panelIron: highContrast ? "#181818" : Core.Theme.panelIron
    readonly property color panelLeather: highContrast ? "#231c15" : Core.Theme.panelLeather
    readonly property color parchment: highContrast ? "#fff3cf" : Core.Theme.parchment
    readonly property color textPrimary: highContrast ? "#ffffff" : Core.Theme.textPrimary
    readonly property color textSecondary: highContrast ? "#f2d899" : Core.Theme.textSecondary
    readonly property color textDisabled: highContrast ? "#a0a0a0" : Core.Theme.textDisabled
    readonly property color borderSubtle: highContrast ? "#8c8c8c" : Core.Theme.borderSubtle
    readonly property color borderStrong: highContrast ? "#f0c674" : Core.Theme.borderStrong
    readonly property color accent: highContrast ? "#ffb347" : Core.Theme.accent
    readonly property color focus: highContrast ? "#ffffff" : Core.Theme.accentBright

    // Writing on parchment: iron-gall ink, and the red the Romans painted into
    // the letters of an inscription for anything that heads a passage.
    readonly property color ink: highContrast ? "#000000" : Core.Theme.ink
    readonly property color inkMuted: highContrast ? "#1a1a1a" : Core.Theme.inkMuted
    // Words over the open field, and the dark line that sets them off from it.
    readonly property color limewash: Core.Theme.limewash
    readonly property color limewashEdge: Core.Theme.limewashEdge
    readonly property color rubric: highContrast ? "#5a0000" : Core.Theme.rubric

    readonly property string grainTexture: "qrc:/assets/visuals/ui/iron_grain.png"
    readonly property string parchmentTexture: "qrc:/assets/visuals/ui/parchment.png"
    readonly property real grainStrength: highContrast ? 0 : 0.028
    readonly property color shadow: "#99000000"

    readonly property color success: highContrast ? "#7ee39a" : (A11y.redGreenImpaired ? "#56b4e9" : Core.Theme.success)
    readonly property color danger: highContrast ? "#ff6767" : (A11y.redGreenImpaired ? "#ff8c42" : Core.Theme.danger)
    readonly property color warning: highContrast ? "#ffd54f" : (A11y.blueYellowImpaired ? "#ff9ec4" : Core.Theme.warning)
    readonly property color selection: highContrast ? "#67b7ff" : (A11y.blueYellowImpaired ? "#d98cff" : Core.Theme.selection)

    readonly property color surfaceDisabled: highContrast ? "#1a1a1a" : Core.Theme.disabledBg
    readonly property color scrim: Core.Theme.dim

    // A broad wash marks a selection. The solid pigment marks an order.
    readonly property color rowFill: highContrast ? panelIron : Qt.alpha(panelIron, 0.36)
    readonly property color rowHoverFill: highContrast ? "#292929" : Qt.lighter(panelIron, 1.38)
    readonly property color rowSelectedFill: highContrast ? "#17375a" : Qt.tint(backgroundRaised, Qt.alpha(selection, 0.65))
    readonly property color orderFill: highContrast || A11y.blueYellowImpaired ? Qt.darker(selection, 2.4) : selection

    // Whether something lies on parchment: the nearest surface around it says so.
    function on_paper(item) {
        for (let around = item; around; around = around.parent) {
            if (around.paper !== undefined)
                return around.paper;
        }
        return false;
    }

    // A colour of writing, as it stands on the surface under "item": on parchment every
    // tone has its ink.
    function written(item, tone) {
        if (!root.on_paper(item))
            return tone;
        if (Qt.colorEqual(tone, root.textPrimary))
            return root.ink;
        if (Qt.colorEqual(tone, root.textSecondary) || Qt.colorEqual(tone, root.borderStrong))
            return root.inkMuted;
        if (Qt.colorEqual(tone, root.textDisabled))
            return Qt.alpha(root.inkMuted, 0.6);
        if (Qt.colorEqual(tone, root.success))
            return root.highContrast ? "#003a10" : "#2f4d1c";
        if ([root.accent, root.warning, root.danger].some(loud => Qt.colorEqual(tone, loud)))
            return root.rubric;
        return tone;
    }

    function rowColor(selected, hovered) {
        return selected ? root.rowSelectedFill : hovered ? root.rowHoverFill : root.rowFill;
    }

    readonly property color edgeHighlight: highContrast ? "transparent" : Qt.rgba(1, 0.93, 0.78, 0.09)
    readonly property real shadowStrength: highContrast ? 0 : 1

    function sheenTop(base) {
        return root.highContrast ? base : Qt.lighter(base, 1.16);
    }

    function sheenBottom(base) {
        return root.highContrast ? base : Qt.darker(base, 1.14);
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
            return root.selection;
        case "disabled":
            return root.textDisabled;
        default:
            return root.accent;
        }
    }
}
