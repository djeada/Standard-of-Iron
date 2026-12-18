import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Rectangle {
    id: chip

    property string caption: ""
    property string value: ""
    property string emblem_source: ""
    property string vector_icon: ""
    property color vector_accent: Design.Theme.accent
    property color value_color: Design.Theme.textPrimary
    property color outline: Design.Theme.borderStrong
    property bool interactive: false
    property bool dimmed: false
    property string tooltip_text: ""

    readonly property bool engaged: chip_mouse.containsMouse && interactive
    readonly property bool roomy: chip.width >= Design.Metrics.space24 * 5
    readonly property bool value_fits: value_metrics.advanceWidth <= text_area.width

    signal activated

    implicitWidth: Design.Metrics.space24 * 4
    implicitHeight: Math.max(Design.Metrics.controlHeight + Design.Metrics.space8, text_column.implicitHeight + Design.Metrics.space8)
    color: "transparent"
    opacity: dimmed ? 0.45 : 1

    // A chip you can change is an iron key; a fact about the map is lettered
    // straight onto the board. Either one carries an edge only when the edge
    // means something: a seat's colour, a problem, the seat in focus.
    readonly property bool marked: !Qt.colorEqual(chip.outline, Design.Theme.borderStrong)

    Design.IronPlate {
        anchors.fill: parent
        visible: chip.interactive || chip.marked
        fill: chip.engaged ? Qt.lighter(Design.Theme.panelIron, 1.35) : Qt.lighter(Design.Theme.panelIron, 1.12)
        fillOpacity: chip.interactive ? 1 : 0
        bevel: chip.interactive ? 1 : 0
        outlined: chip.interactive
        chamfer: Design.Metrics.chamferSmall
        edge: chip.marked ? chip.outline : "transparent"
        edgeWidth: chip.marked ? Design.Metrics.borderFocus : 0
    }
    ToolTip.visible: chip_mouse.containsMouse && tooltip_text !== ""
    ToolTip.text: chip.value_fits ? tooltip_text : chip.value + "\n" + tooltip_text
    ToolTip.delay: Design.Metrics.tooltipDelay

    Image {
        id: emblem

        width: emblem.visible ? Design.Metrics.iconMedium : 0
        height: Design.Metrics.iconMedium
        visible: chip.emblem_source !== "" && chip.roomy
        source: chip.emblem_source
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: false

        anchors {
            left: parent.left
            leftMargin: Theme.spacingSmall
            verticalCenter: parent.verticalCenter
        }
    }

    Design.IronVectorIcon {
        id: glyph

        width: glyph.visible ? Design.Metrics.iconMedium : 0
        height: Design.Metrics.iconMedium
        visible: chip.vector_icon !== "" && chip.roomy
        iconId: chip.vector_icon
        accent: chip.vector_accent

        anchors {
            left: parent.left
            leftMargin: Theme.spacingSmall
            verticalCenter: parent.verticalCenter
        }
    }

    Item {
        id: text_area

        anchors {
            left: emblem.visible ? emblem.right : (glyph.visible ? glyph.right : parent.left)
            right: parent.right
            top: parent.top
            bottom: parent.bottom
            leftMargin: chip.roomy ? Theme.spacingSmall : Design.Metrics.space4
            rightMargin: chip.roomy ? Theme.spacingSmall : Design.Metrics.space4
        }

        Column {
            id: text_column

            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            spacing: 1

            Text {
                width: parent.width
                text: chip.caption
                visible: chip.caption !== ""
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.caption
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: Design.Typography.minimumSize
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
            }

            Text {
                width: parent.width
                text: chip.value
                color: chip.value_color
                font.pixelSize: Design.Typography.caption
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.NoWrap
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: Design.Typography.minimumSize
                maximumLineCount: 1
                elide: Text.ElideRight
            }
        }

        TextMetrics {
            id: value_metrics

            text: chip.value
            font.pixelSize: Design.Typography.caption
            font.bold: true
        }
    }

    MouseArea {
        id: chip_mouse

        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: chip.interactive ? Qt.LeftButton : Qt.NoButton
        cursorShape: chip.interactive ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: {
            Design.UiSound.toggle();
            chip.activated();
        }
    }
}
