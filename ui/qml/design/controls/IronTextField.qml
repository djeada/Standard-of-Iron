import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

// Where the player writes: a slot cut into the plate. One field for names,
// addresses, searches and chat, so a place to type always looks like one.
TextField {
    id: control

    color: Design.Theme.written(control, Design.Theme.textPrimary)
    placeholderTextColor: Design.Theme.textDisabled
    selectionColor: Design.Theme.accent
    selectedTextColor: Design.Theme.backgroundDeep
    selectByMouse: true
    hoverEnabled: true
    implicitHeight: Math.max(Design.Metrics.controlHeight, Design.Metrics.minTouchTarget)
    leftPadding: Design.Metrics.space12
    rightPadding: Design.Metrics.space12
    verticalAlignment: TextInput.AlignVCenter
    font.family: Design.Typography.family
    font.pixelSize: Design.Typography.body

    // Turned on when what is written cannot be used.
    property bool invalid: false

    background: Design.IronWell {
        fill: paper ? Qt.alpha(Design.Theme.ink, control.hovered || control.activeFocus ? 0.16 : 0.1) : control.hovered || control.activeFocus ? Design.Theme.backgroundRaised : Design.Theme.backgroundDeep
        edge: control.invalid ? Design.Theme.danger : control.activeFocus ? Design.Theme.focus : "transparent"
        edgeWidth: control.invalid || control.activeFocus ? Design.Metrics.borderFocus : 0
    }
}
