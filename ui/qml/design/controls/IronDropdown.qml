import QtQuick 2.15
import QtQuick.Controls 2.15
import ".." as Design

ComboBox {
    id: control

    property string accessibleName: ""
    property string disabledReason: ""

    property bool blocked: false
    readonly property bool interactive: enabled && !blocked
    property bool pickedWhileOpen: false

    property var labelFor: function (data) {
        return data;
    }

    readonly property bool showFocusRing: visualFocus || popup.visible || (Design.A11y.alwaysShowFocus && activeFocus)

    function resolveLabel(data) {
        return (typeof labelFor === "function") ? labelFor(data) : data;
    }

    implicitHeight: Math.max(Design.Metrics.controlHeight, Design.Metrics.minTouchTarget)
    Accessible.name: accessibleName
    Accessible.description: interactive ? displayText : disabledReason

    Connections {
        function onActivated(index) {
            control.pickedWhileOpen = true;
            Design.UiSound.activate();
        }

        function onHoveredChanged() {
            if (control.hovered && control.interactive)
                Design.UiSound.hover();
        }

        target: control
    }

    MouseArea {
        anchors.fill: parent
        enabled: control.blocked
        visible: enabled
        acceptedButtons: Qt.AllButtons
        cursorShape: Qt.ForbiddenCursor
        onPressed: Design.UiSound.warning()
    }

    Connections {
        function onOpened() {
            Design.UiSound.panelOpen();
        }

        function onClosed() {
            Qt.callLater(function () {
                    if (!control.pickedWhileOpen)
                        Design.UiSound.panelClose();
                    control.pickedWhileOpen = false;
                });
        }

        target: control.popup
    }

    contentItem: Text {
        text: control.displayText
        color: Design.Theme.written(control, control.interactive ? Design.Theme.textPrimary : Design.Theme.textDisabled)
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.label
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        leftPadding: Design.Metrics.space8
        rightPadding: control.indicator.width + Design.Metrics.space8
    }

    background: Design.IronPlate {
        readonly property bool paper: Design.Theme.on_paper(control.parent)

        fill: paper ? Qt.alpha(Design.Theme.ink, control.hovered || control.popup.visible ? 0.16 : 0.1) : !control.interactive ? Design.Theme.surfaceDisabled : (control.hovered || control.popup.visible) ? Design.Theme.panelLeather : Qt.lighter(Design.Theme.panelIron, 1.16)
        bevel: control.interactive ? 1 : 0.4
        chamfer: Design.Metrics.chamferSmall
        edge: control.showFocusRing && control.interactive ? Design.Theme.focus : "transparent"
        edgeWidth: control.showFocusRing && control.interactive ? Design.Metrics.borderFocus : 0
    }

    indicator: Text {
        x: control.width - width - Design.Metrics.space8
        y: control.topPadding + (control.availableHeight - height) / 2
        text: Design.Icons.disclosureOpen
        color: Design.Theme.written(control, control.interactive ? Design.Theme.textSecondary : Design.Theme.textDisabled)
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.body
    }

    delegate: ItemDelegate {
        id: entry

        required property int index
        required property var modelData

        width: control.width
        height: Math.max(Design.Metrics.controlHeight, Design.Metrics.minTouchTarget)
        highlighted: control.highlightedIndex === entry.index

        contentItem: Text {
            text: control.resolveLabel(entry.modelData)
            color: control.currentIndex === entry.index ? Design.Theme.accent : Design.Theme.textPrimary
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.label
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }

        background: Design.IronRowFace {
            selected: control.currentIndex === entry.index
            hovered: entry.highlighted
        }
    }

    popup: Popup {
        y: control.height
        width: control.width
        implicitHeight: Math.min(contentItem.implicitHeight, Design.Metrics.space24 * 12)
        padding: Design.Metrics.borderThin

        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator {
            }
        }

        background: Design.IronPlate {
            fill: Design.Theme.backgroundRaised
            chamfer: 0

            Design.IronShadow {
            }
        }

        enter: Transition {
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: Design.Motion.fast
            }
        }
    }
}
