import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

Item {
    id: card

    required property int index
    required property var entry
    required property var action
    required property bool trading
    required property bool compact
    required property var parentSkill
    required property var scaled
    required property var fontSize
    signal selected
    signal ordered

    readonly property bool complete: entry.learned === true || entry.owned === true
    objectName: "rpgChoice_" + index

    Rectangle {
        visible: !!card.parentSkill
        anchors.horizontalCenter: parent.horizontalCenter
        y: -height / 2
        width: Math.max(2, card.scaled(3))
        height: 2 * card.scaled(12)
        color: card.parentSkill && card.parentSkill.learned ? Design.Theme.focus : Design.Theme.borderStrong
    }

    Design.IronPlate {
        id: face
        anchors.fill: parent
        anchors.margins: card.scaled(10)
        fill: card.complete ? Qt.tint(Design.Theme.panelIron, Qt.rgba(Design.Theme.success.r, Design.Theme.success.g, Design.Theme.success.b, 0.1)) : selectArea.containsMouse ? Qt.lighter(Design.Theme.panelIron, 1.18) : Design.Theme.backgroundRaised
        edge: Design.Theme.accent
        edgeWidth: card.GridView.isCurrentItem ? Math.max(2, card.scaled(2)) : 0
        chamfer: card.scaled(8)
        recessed: card.complete
    }

    MouseArea {
        id: selectArea
        anchors.fill: face
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: card.selected()
    }

    WeaponIcon {
        id: weapon
        readonly property string iconSignature: JSON.stringify(card.entry.icon || {})
        onIconSignatureChanged: icon = card.entry.icon || ({})
        visible: card.trading && !card.compact && !card.entry.ware
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: face.top
        anchors.topMargin: card.scaled(12)
        // The picture gives way before a long name runs into the numbers.
        readonly property real spare: face.height - nameLabel.implicitHeight - stats.height - order.height - card.scaled(52)
        width: card.trading && !card.compact ? Math.max(0, Math.min(face.width * 0.65, face.height * 0.27, spare)) : 0
        height: width
        dimmed: card.complete
    }

    Text {
        objectName: "rpgWareGlyph_" + card.index
        visible: card.trading && !card.compact && !!card.entry.ware
        anchors.centerIn: weapon
        text: ({
                "dressing": Design.Icons.heal,
                "shield": Design.Icons.defense,
                "cloak": Design.Icons.autoGather
            })[card.entry.ware] || ""
        color: card.complete ? Design.Theme.success : Design.Theme.focus
        font.family: Design.Typography.family
        font.pixelSize: Math.round(weapon.height * 0.7)
    }

    Text {
        id: nameLabel
        objectName: "rpgOfferName_" + card.index
        anchors.left: face.left
        anchors.right: face.right
        anchors.margins: card.scaled(12)
        anchors.top: weapon.bottom
        anchors.topMargin: weapon.width ? card.scaled(8) : 0
        text: card.entry.name || ""
        horizontalAlignment: Text.AlignHCenter
        color: card.complete ? Design.Theme.success : Design.Theme.focus
        font.family: Design.Typography.displayFamily
        font.pixelSize: card.fontSize(Design.Typography.subheading)
        font.weight: Design.Typography.bold
        wrapMode: Text.WordWrap
        maximumLineCount: 2
        elide: Text.ElideRight
    }

    Text {
        anchors.left: nameLabel.left
        anchors.right: nameLabel.right
        anchors.top: nameLabel.bottom
        anchors.topMargin: card.scaled(4)
        anchors.bottom: stats.top
        anchors.bottomMargin: card.scaled(6)
        visible: height >= font.pixelSize * 1.2
        text: card.entry.description || ""
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.WordWrap
        elide: Text.ElideRight
        color: Design.Theme.parchment
        font.family: Design.Typography.family
        font.pixelSize: card.fontSize(Design.Typography.body)
        // Rather a size smaller than a sentence cut short.
        fontSizeMode: Text.Fit
        minimumPixelSize: card.fontSize(Design.Typography.eyebrow)
    }

    Column {
        id: stats
        anchors.left: nameLabel.left
        anchors.right: nameLabel.right
        anchors.bottom: order.top
        anchors.bottomMargin: card.scaled(10)
        spacing: card.scaled(4)

        Repeater {
            model: card.trading && card.entry.stats ? Math.min(3, card.entry.stats.length) : 0

            Item {
                id: stat
                required property int index
                readonly property var dataRow: (card.entry.stats || [])[index] || ({})
                objectName: "rpgOfferStat_" + card.index + "_" + dataRow.key
                width: stats.width
                height: value.implicitHeight

                Text {
                    anchors.left: parent.left
                    anchors.right: value.left
                    anchors.rightMargin: card.scaled(4)
                    text: stat.dataRow.label || ""
                    color: Design.Theme.textSecondary
                    elide: Text.ElideRight
                    font.family: Design.Typography.family
                    font.pixelSize: card.fontSize(Design.Typography.caption)
                }

                Text {
                    id: value
                    anchors.right: delta.left
                    anchors.rightMargin: delta.width > 0 ? card.scaled(8) : 0
                    text: stat.dataRow.value || ""
                    color: Design.Theme.parchment
                    font.family: Design.Typography.family
                    font.pixelSize: card.fontSize(Design.Typography.caption)
                    font.weight: Design.Typography.bold
                }

                Text {
                    id: delta
                    anchors.right: parent.right
                    text: stat.dataRow.delta ? (stat.dataRow.trend > 0 ? "▲ " : "▼ ") + stat.dataRow.delta : ""
                    color: stat.dataRow.trend > 0 ? Design.Theme.success : Design.Theme.danger
                    font.family: Design.Typography.family
                    font.pixelSize: card.fontSize(Design.Typography.caption)
                    font.weight: Design.Typography.bold
                }
            }
        }
    }

    Design.IronButton {
        id: order
        property string pressedId: ""
        objectName: "rpgOrder_" + card.index
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: face.bottom
        anchors.bottomMargin: card.scaled(12)
        width: Math.min(face.width - card.scaled(24), Math.max(implicitWidth, card.scaled(180)))
        height: card.scaled(40)
        focusPolicy: Qt.NoFocus
        uiSound: "none"
        text: card.action.label
        blocked: !card.action.allowed
        tone: blocked ? "secondary" : "primary"
        onPressed: pressedId = card.entry.id
        onClicked: {
            if (pressedId !== card.entry.id)
                return;
            card.ordered();
        }
    }
}
