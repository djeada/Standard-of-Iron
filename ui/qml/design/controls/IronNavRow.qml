import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import ".." as Design

// One entry of a side rail: a numbered seal, a name and, when it has one, a
// line saying what is behind it. The chosen entry carries the brass edge every
// picked row in the game carries.
AbstractButton {
    id: control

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

    background: Design.IronRowFace {
        selected: control.selected
        hovered: control.hovered
        pressed: control.down
        focusRing: control.showFocusRing
    }

    contentItem: RowLayout {
        id: body

        spacing: Design.Metrics.space12

        Design.IronHedera {
            Layout.leftMargin: Design.Metrics.space12
            Layout.alignment: Qt.AlignVCenter
            opacity: control.selected ? 1 : 0
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.rightMargin: Design.Metrics.space12
            spacing: 0

            Text {
                objectName: "navRowLabel"
                Layout.fillWidth: true
                text: control.text
                color: control.selected ? Design.Theme.accent : control.hovered ? Design.Theme.textPrimary : Design.Theme.textSecondary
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
