import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// A single marker above the site the commander can interact with. The compass
// carries directions when the site is off screen.
Item {
    id: root

    required property var projector
    property var target: null
    property bool active: false
    property real leftInset: 0
    property real rightInset: 0
    readonly property bool tracking: active && target !== null && !target.progress && (!!target.signal || (target.distance > 10 && target.distance <= 48))
    readonly property var point: {
        if (!tracking || !projector || !projector.ready)
            return null;
        var tick = projector.tick;
        var above = target.post ? 5.2 : (target.signal ? 2.1 : 4.1);
        return projector.project(target.world_x, (target.world_y || 0) + above, target.world_z);
    }
    readonly property color tint: target && target.progress ? Design.Theme.success : Design.Theme.accent

    objectName: "missionWaymark"
    enabled: false
    visible: point !== null && x >= leftInset && x + width <= parent.width - rightInset && y > projector.topInset && y + height < parent.height - projector.bottomInset
    width: label.width + Design.Metrics.space16
    height: label.height + Design.Metrics.space16
    x: point ? Math.round(point.x - width * 0.5) : 0
    y: point ? Math.round(point.y - height) : 0

    Rectangle {
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width
        height: label.height + Design.Metrics.space4
        radius: Design.Metrics.radiusSmall
        color: Design.Theme.backgroundDeep
        opacity: 0.85
        border.color: root.tint
        border.width: Design.Metrics.borderThin
    }

    Text {
        id: label

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: Design.Metrics.space2
        text: root.target ? root.target.name : ""
        color: root.tint
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.caption
        font.weight: Design.Typography.bold
    }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        width: Design.Metrics.space8
        height: width
        rotation: 45
        color: root.tint
        border.color: Design.Theme.backgroundDeep
        border.width: Design.Metrics.borderThin
    }
}
