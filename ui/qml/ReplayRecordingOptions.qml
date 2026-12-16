import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron.Design 1.0 as Design

Flow {
    id: root

    readonly property bool record_match: record_check.checked
    readonly property bool record_view: record_check.checked && view_check.checked

    spacing: Design.Metrics.space12
    layoutDirection: LayoutMirroring.enabled ? Qt.RightToLeft : Qt.LeftToRight
    onVisibleChanged: {
        if (visible) {
            record_check.checked = false;
            view_check.checked = false;
        }
    }

    Design.IronCheckBox {
        id: record_check

        objectName: "recordMatchCheckBox"
        text: qsTr("Record match")
        description: qsTr("Keep this match’s command log on this device.")
        ToolTip.visible: hovered
        ToolTip.text: description
        ToolTip.delay: Design.Metrics.tooltipDelay
    }

    Design.IronCheckBox {
        id: view_check

        objectName: "recordReplayViewCheckBox"
        visible: root.record_match
        text: qsTr("Include camera and selection")
        description: qsTr("Save the camera, selections and pointer in a separate file beside the match.")
        ToolTip.visible: hovered
        ToolTip.text: description
        ToolTip.delay: Design.Metrics.tooltipDelay
    }
}
