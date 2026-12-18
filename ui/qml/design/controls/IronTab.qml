import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

// One leaf of a tab strip. The open page's tab is pressed into the strip like
// any other chosen thing; the rest are letters on it.
TabButton {
    id: tab

    property int fontSize: Design.Typography.label

    implicitHeight: Design.Metrics.controlHeight
    hoverEnabled: true
    Accessible.name: text

    contentItem: Text {
        text: tab.text
        color: tab.checked ? Design.Theme.accent : tab.hovered ? Design.Theme.textPrimary : Design.Theme.textSecondary
        font.family: Design.Typography.family
        font.pixelSize: tab.fontSize
        font.weight: tab.checked ? Design.Typography.medium : Design.Typography.regular
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Design.IronRowFace {
        readonly property bool ringed: tab.visualFocus || (Design.A11y.alwaysShowFocus && tab.activeFocus)

        visible: tab.checked || tab.hovered || ringed
        selected: tab.checked
        hovered: tab.hovered
        focusRing: ringed
    }
}
