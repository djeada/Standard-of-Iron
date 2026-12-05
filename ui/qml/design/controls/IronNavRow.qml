import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import ".." as Design

// One entry of a side rail: a numbered seal, a name and, when it has one, a
// line saying what is behind it. The chosen entry carries the brass edge every
// picked row in the game carries.
AbstractButton {
    id: control

    property string numeral: ""
    property string caption: ""
    property bool selected: false
    property string accessibleName: text

    readonly property bool showFocusRing: visualFocus || (Design.A11y.alwaysShowFocus && activeFocus)

    implicitHeight: Math.max(Design.Metrics.minTouchTarget, body.implicitHeight + Design.Metrics.space12 * 2)
    implicitWidth: Design.A11y.scaled(200)
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.PageTab
    Accessible.name: accessibleName
    Accessible.description: caption

    Connections {
        function onClicked() {
            Design.UiSound.tabSwitch();
        }

        function onHoveredChanged() {
            if (control.hovered && !control.selected)
                Design.UiSound.hover();
        }

        target: control
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        cursorShape: Qt.PointingHandCursor
    }

    background: Rectangle {
        radius: Design.Metrics.radiusSmall
        color: Design.Theme.rowColor(control.selected, control.hovered || control.down)
        border.width: control.showFocusRing ? Design.Metrics.borderFocus : Design.Metrics.borderThin
        border.color: control.showFocusRing ? Design.Theme.focus : Design.Theme.rowEdge(control.selected, control.hovered)

        Behavior on color  {
            ColorAnimation {
                duration: Design.Motion.fast
            }
        }

        Behavior on border.color  {
            ColorAnimation {
                duration: Design.Motion.fast
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.margins: Design.Metrics.borderThin
            width: Design.Metrics.space4
            radius: Design.Metrics.radiusSmall
            color: Design.Theme.accent
            opacity: control.selected ? 1 : 0

            Behavior on opacity  {
                NumberAnimation {
                    duration: Design.Motion.fast
                }
            }
        }
    }

    contentItem: RowLayout {
        id: body

        spacing: Design.Metrics.space12

        Rectangle {
            Layout.leftMargin: Design.Metrics.space12
            Layout.alignment: Qt.AlignVCenter
            visible: control.numeral.length > 0
            implicitWidth: Design.Metrics.iconMedium + Design.Metrics.space4
            implicitHeight: implicitWidth
            radius: width / 2
            color: control.selected ? Design.Theme.accent : Design.Theme.backgroundDeep
            border.width: Design.Metrics.borderThin
            border.color: control.selected ? Design.Theme.focus : Design.Theme.borderStrong

            Text {
                anchors.centerIn: parent
                text: control.numeral
                color: control.selected ? Design.Theme.backgroundDeep : Design.Theme.textSecondary
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.caption
                font.weight: Design.Typography.bold
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: control.numeral.length > 0 ? 0 : Design.Metrics.space16
            Layout.rightMargin: Design.Metrics.space12
            spacing: 0

            Text {
                objectName: "navRowLabel"
                Layout.fillWidth: true
                text: control.text
                color: control.selected ? Design.Theme.textPrimary : control.hovered ? Design.Theme.textPrimary : Design.Theme.textSecondary
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.body
                font.weight: Design.Typography.bold
                elide: Text.ElideRight
            }

            Text {
                Layout.fillWidth: true
                visible: control.caption.length > 0
                text: control.caption
                color: Design.Theme.textSecondary
                opacity: control.selected ? 1 : 0.8
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.caption
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
        }
    }
}
