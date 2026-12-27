import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

// Where the player writes: a line on the page. One field for names, addresses,
// searches and chat, so a place to type always looks like one.
TextField {
    id: control

    color: Design.Theme.ink
    placeholderTextColor: Design.Theme.inkFaint
    selectionColor: Design.Theme.pigment
    selectedTextColor: Design.Theme.limewash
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
        ruled: true
        color: control.hovered || control.activeFocus ? Design.Theme.wash : "transparent"
        edge: control.invalid ? Design.Theme.danger : control.activeFocus ? Design.Theme.focus : Design.Theme.line
        edgeWidth: control.invalid || control.activeFocus ? Design.Metrics.borderFocus : Design.Metrics.borderThin
    }
}
