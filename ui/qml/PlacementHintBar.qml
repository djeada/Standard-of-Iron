import QtQuick 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Design.IronPanel {
    id: bar

    property var placement: null
    property real maximumWidth: 640

    readonly property bool placing: bar.placement !== null && bar.placement.is_placing_construction === true
    readonly property string item: bar.placing ? (bar.placement.pending_builder_construction_type || bar.placement.pending_building_type || "") : ""
    readonly property int wall_pieces: bar.placing ? (bar.placement.construction_preview_segment_count || 0) : 0
    readonly property real chrome_width: cancelButton.implicitWidth + Design.Metrics.space16 + bar.contentPadding * 2

    function turn_keys() {
        return InputBindings.display_shortcut_for("rts.build_rotate_left") + " " + InputBindings.display_shortcut_for("rts.build_rotate_right");
    }

    function controls_text() {
        switch (bar.item) {
        case "wall_segment":
            return qsTr("Drag to draw the wall, turning to round a corner. Wheel or %1 swaps the corner. Hold Shift to keep drawing.").arg(bar.turn_keys());
        case "wall_gate":
            return qsTr("Click a straight wall to insert a gate, or click open ground to build one. Wheel or %1 turns it. Hold Shift to place more.").arg(bar.turn_keys());
        case "defense_tower":
            return qsTr("Click a completed wall to insert a tower, or click open ground to build one.");
        case "wall_ladder":
            return qsTr("Click behind your wall to lean a ladder on it. Hold Shift to place more.");
        case "collect":
        case "cut_tree":
        case "collect_stone":
        case "collect_iron_ore":
        case "harvest_grain":
        case "slaughter_sheep":
            return qsTr("Left-click what the builders should work.");
        default:
            return qsTr("Left-click to place. Wheel or %1 turns it. Hold Shift to place more.").arg(bar.turn_keys());
        }
    }

    objectName: "placementHintBar"
    visible: bar.placing
    raised: true
    still: true
    accessibleName: qsTr("Placement controls")
    implicitWidth: Math.min(bar.maximumWidth, Math.max(controls.implicitWidth, summary.implicitWidth) + bar.chrome_width)
    implicitHeight: row.implicitHeight + bar.contentPadding * 2
    width: implicitWidth
    height: implicitHeight

    RowLayout {
        id: row

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: Design.Metrics.space16

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Design.Metrics.space4

            Text {
                id: summary

                Layout.fillWidth: true
                visible: bar.wall_pieces > 0
                color: Design.Theme.textPrimary
                wrapMode: Text.WordWrap
                text: bar.placement && bar.placement.construction_preview_replacement ? bar.placement.construction_preview_replacement : bar.wall_pieces > 0 ? qsTr("%1/%2 walls  •  %3 wood").arg(bar.placement.construction_preview_valid_segment_count).arg(bar.wall_pieces).arg(bar.placement.construction_preview_total_cost) : ""
                font.pixelSize: Design.Typography.label
            }

            Text {
                Layout.fillWidth: true
                visible: bar.placement && bar.placement.construction_preview_active && !bar.placement.construction_preview_valid
                text: visible ? bar.placement.construction_preview_reason : ""
                wrapMode: Text.WordWrap
                color: Design.Theme.textPrimary
                font.pixelSize: Design.Typography.caption
            }

            Text {
                id: controls

                Layout.fillWidth: true
                color: Design.Theme.textPrimary
                text: bar.controls_text()
                wrapMode: Text.WordWrap
                font.pixelSize: Design.Typography.caption
            }

            Text {
                Layout.fillWidth: true
                color: Design.Theme.textSecondary
                text: qsTr("Right-click or Esc cancels. Stop ends work already ordered and refunds it.")
                wrapMode: Text.WordWrap
                font.pixelSize: Design.Typography.caption
            }
        }

        Design.IronButton {
            id: cancelButton

            objectName: "placementCancelButton"
            text: qsTr("Cancel")
            onClicked: {
                if (bar.placement !== null)
                    bar.placement.on_construction_cancel();
            }
        }
    }
}
