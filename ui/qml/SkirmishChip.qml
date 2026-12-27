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
    property color vector_accent: Design.Theme.rubric
    property color value_color: Design.Theme.ink
    property color outline: Design.Theme.line
    property bool interactive: false
    property bool dimmed: false
    property string tooltip_text: ""

    readonly property bool engaged: chip_mouse.containsMouse && interactive
    readonly property bool roomy: chip.width >= Design.Metrics.space24 * 5
    readonly property bool value_fits: value_metrics.advanceWidth <= text_area.width
    // A value of several words that is too long takes the line of the caption as well.
    readonly property bool takes_both_lines: value_metrics.advanceWidth * Design.Typography.minimumSize / Design.Typography.caption > text_area.width * 0.96 && /[\s-]/.test(chip.value)

    signal activated

    implicitWidth: Design.Metrics.space24 * 4
    implicitHeight: Math.max(Design.Metrics.controlHeight + Design.Metrics.space8, text_column.implicitHeight + Design.Metrics.space8)
    color: "transparent"
    opacity: dimmed ? 0.45 : 1

    // What can be changed stands on a line; a fact about the map is only written. The line
    // is drawn thicker where its colour means something: the seat's own, a problem, the
    // seat in focus.
    readonly property bool marked: !Qt.colorEqual(chip.outline, Design.Theme.line)

    Design.IronWell {
        anchors.fill: parent
        visible: chip.interactive || chip.marked
        ruled: true
        color: chip.engaged ? Design.Theme.wash : "transparent"
        edge: chip.outline
        edgeWidth: chip.marked ? Design.Metrics.space4 : Design.Metrics.borderThin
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
                visible: chip.caption !== "" && !chip.takes_both_lines
                color: Design.Theme.inkMuted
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
                wrapMode: chip.takes_both_lines ? Text.WordWrap : Text.NoWrap
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: Design.Typography.minimumSize
                maximumLineCount: chip.takes_both_lines ? 2 : 1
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
