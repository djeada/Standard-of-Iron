import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

// The highest difficulty a campaign mission has been won on. It names the preset and
// draws that preset's own icon, so the cue never rests on colour alone. Hidden while the
// difficulty is unknown, which is what a win recorded before difficulties were kept shows.
Rectangle {
    id: root

    property string difficulty_id: ""
    property int icon_size: Design.Metrics.iconSmall

    readonly property bool known: root.difficulty_id !== ""
    readonly property string description: qsTr("Cleared on %1").arg(DifficultyCatalog.name_for(root.difficulty_id))

    visible: root.known
    implicitWidth: badge.implicitWidth + Design.Metrics.space8 * 2
    implicitHeight: Math.max(badge.implicitHeight, root.icon_size) + 4
    radius: Design.Metrics.radiusSmall
    color: Qt.rgba(0.1, 0.07, 0.05, 0.82)
    border.color: DifficultyCatalog.accent_for(root.difficulty_id)
    border.width: 1

    Accessible.role: Accessible.StaticText
    Accessible.name: root.description

    DifficultyBadge {
        id: badge

        anchors.centerIn: parent
        difficulty_id: root.difficulty_id
        icon_size: root.icon_size
    }

    HoverHandler {
        id: hover
    }

    ToolTip.visible: hover.hovered && root.known
    ToolTip.delay: 400
    ToolTip.text: root.description
}
