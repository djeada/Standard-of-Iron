import QtQuick 2.15
import QtQuick.Layouts 1.15
import ".." as Design

// A key and what it does, for the strip of hints along the foot of a screen:
// the key stamped into the plate, the action written beside it (or under it,
// when the strip is too narrow to run them side by side).
GridLayout {
    id: root

    property string key: ""
    property string action: ""
    property bool stacked: false
    property alias color: caption.color
    // Written over the open field.
    property bool lime: false
    // The HUD sizes its own lettering; a strip on a screen takes the defaults.
    property int keySize: Design.Typography.eyebrow
    property int actionSize: Design.Typography.caption

    columns: stacked ? 1 : 2
    columnSpacing: Design.Metrics.space8
    rowSpacing: Design.Metrics.space2

    Design.IronHotkeyLabel {
        Layout.alignment: Qt.AlignHCenter | Qt.AlignVCenter
        text: root.key
        lime: root.lime
        pixelSize: root.keySize
    }

    Text {
        id: caption

        Layout.fillWidth: true
        Layout.alignment: Qt.AlignVCenter
        horizontalAlignment: root.stacked ? Text.AlignHCenter : Text.AlignLeft
        elide: Text.ElideRight
        text: root.action
        color: root.lime ? Design.Theme.limewash : Design.Theme.written(root, Design.Theme.textSecondary)
        font.family: Design.Typography.family
        font.pixelSize: root.actionSize
        font.bold: root.lime
        style: root.lime ? Text.Outline : Text.Normal
        styleColor: Design.Theme.limewashEdge
    }
}
