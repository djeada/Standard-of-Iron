import QtQuick 2.15
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0 as Design

// World-space samples change less often than the camera. Reproject the last
// sample while panning instead of querying the simulation on every frame.
Item {
    id: marks

    required property var orders
    required property var projector
    property bool planning: false
    property var sample: ({})
    property var preview: ({})
    readonly property var commander: sample.commander || ({})
    readonly property bool banners: Core.UiPreferences.unitBanners
    readonly property real scaleUnit: Math.max(0.9, Math.min(1.5, height / 900)) * Design.A11y.uiScale
    readonly property bool active: visible && !!orders && !!orders.battlefield_marks
    readonly property bool showingMove: active && planning && !!orders.movement_preview
    readonly property var units: sample.units || []
    readonly property var captures: sample.captures || []
    readonly property var veins: sample.veins || []
    readonly property var routes: preview.routes || []
    readonly property var targets: preview.targets || []

    enabled: false
    Accessible.ignored: true
    clip: true
    onActiveChanged: {
        if (!active)
            sample = {};
    }
    onShowingMoveChanged: {
        if (!showingMove)
            preview = {};
    }

    Timer {
        interval: 100
        running: marks.active
        triggeredOnStart: true
        repeat: true
        onTriggered: {
            const next = marks.orders.battlefield_marks(marks.banners);
            if (!next.busy)
                marks.sample = next;
        }
    }

    Timer {
        interval: 180
        running: marks.showingMove
        triggeredOnStart: true
        repeat: true
        onTriggered: {
            const next = marks.orders.movement_preview();
            if (!next.busy)
                marks.preview = next;
        }
    }

    function project(point) {
        if (!point || !projector || !visible)
            return null;
        projector.tick;
        return projector.project(point.x, point.y, point.z);
    }

    component Trace: Item {
        id: trail
        required property var points
        required property color ink
        readonly property var pixels: points.map(point => marks.project(point))

        Repeater {
            model: Math.max(0, trail.pixels.length - 1)

            delegate: Rectangle {
                required property int index
                readonly property var a: trail.pixels[index]
                readonly property var b: trail.pixels[index + 1]
                readonly property real dx: a && b ? b.x - a.x : 0
                readonly property real dy: a && b ? b.y - a.y : 0

                visible: !!a && !!b
                x: a ? a.x : 0
                y: a ? a.y - height / 2 : 0
                height: 4 * marks.scaleUnit
                width: Math.hypot(dx, dy) + 1
                color: Design.Theme.limewashEdge
                rotation: Math.atan2(dy, dx) * 180 / Math.PI
                transformOrigin: Item.Left
                antialiasing: true

                Rectangle {
                    anchors.fill: parent
                    anchors.topMargin: 1
                    anchors.bottomMargin: 1
                    color: trail.ink
                }
            }
        }
    }

    component FieldLabel: Rectangle {
        property alias text: caption.text
        property alias ink: caption.color
        width: caption.implicitWidth + 12 * marks.scaleUnit
        height: caption.implicitHeight + 6 * marks.scaleUnit
        radius: 3 * marks.scaleUnit
        color: Qt.alpha(Design.Theme.night, 0.9)
        border.color: Qt.alpha(caption.color, 0.6)
        Text {
            id: caption
            anchors.centerIn: parent
            font.pixelSize: Design.Typography.caption
            font.family: Design.Typography.family
            font.bold: true
            color: Design.Theme.limewash
        }
    }

    Repeater {
        model: marks.veins.length
        delegate: Item {
            id: vein
            required property int index
            readonly property var info: marks.veins[index] || ({})
            readonly property var anchor: marks.project(info.point)
            readonly property color ink: info.own ? Design.Theme.limewashBad : Design.Theme.ochre

            Trace {
                points: vein.info.ring || []
                ink: vein.ink
            }
            FieldLabel {
                objectName: "veinPayout"
                visible: !!vein.anchor
                x: vein.anchor ? vein.anchor.x - width / 2 : 0
                y: vein.anchor ? vein.anchor.y + 8 : 0
                ink: vein.ink
                text: !vein.info.seconds ? qsTr("Cursed gold") : vein.info.own ? qsTr("+%1 gold in %2s · −%3 HP inside").arg(vein.info.gold).arg(vein.info.seconds).arg(vein.info.damage) : qsTr("Gold in %1s").arg(vein.info.seconds)
            }
        }
    }

    Repeater {
        model: marks.routes.length
        delegate: Trace {
            required property int index
            points: marks.routes[index] || []
            ink: index === 0 ? Design.Theme.limewash : Design.Theme.ochre
        }
    }

    Repeater {
        model: marks.targets.length
        delegate: Rectangle {
            required property int index
            readonly property var target: marks.targets[index] || ({})
            readonly property var anchor: marks.project(target.point)

            visible: !!anchor
            width: Math.round(12 * marks.scaleUnit)
            height: width
            x: anchor ? anchor.x - width / 2 : 0
            y: anchor ? anchor.y - height / 2 : 0
            rotation: target.adjusted ? 45 : 0
            radius: target.adjusted || target.blocked ? 0 : width / 2
            color: Qt.alpha(Design.Theme.night, 0.75)
            border.width: 2
            border.color: target.blocked ? Design.Theme.limewashBad : target.adjusted ? Design.Theme.ochre : Design.Theme.limewashGood
            Text {
                anchors.centerIn: parent
                text: parent.target.blocked ? "×" : ""
                color: parent.border.color
                font.pixelSize: parent.width
                font.bold: true
            }
        }
    }

    // Keep an outlined faction mark even without symbols at long camera distances.
    // Avoid painting several symbols directly over one another in close fighting.
    readonly property var displayed: {
        const used = new Set();
        const result = [];
        const cell = (banners ? 21 : 8) * scaleUnit;
        for (const unit of units) {
            const anchor = project(unit.point);
            if (!anchor)
                continue;
            const key = Math.floor(anchor.x / cell) + "," + Math.floor(anchor.y / cell);
            if (used.has(key) && !unit.leader)
                continue;
            used.add(key);
            result.push({
                    "unit": unit,
                    "anchor": anchor
                });
        }
        return result;
    }

    Repeater {
        model: marks.displayed.length
        delegate: Item {
            id: badge
            required property int index
            readonly property var entry: marks.displayed[index]
            readonly property var info: entry ? entry.unit : ({})
            readonly property bool detailed: marks.banners || info.leader === true
            readonly property int size: Math.round((detailed ? 21 : 9) * marks.scaleUnit)
            visible: !!entry
            x: entry ? Math.round(entry.anchor.x) : 0
            y: entry ? Math.round(entry.anchor.y - size / 2) : 0

            Rectangle {
                anchors.centerIn: parent
                width: badge.size + 3
                height: width
                color: Design.Theme.limewashEdge
                radius: badge.info.enemy ? 2 : width / 2
                rotation: badge.info.enemy ? 45 : 0
                border.color: Design.Theme.limewash
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 2
                    radius: parent.radius
                    color: badge.info.colour || Design.Theme.limewash
                }
            }
            Text {
                anchors.centerIn: parent
                visible: badge.detailed
                text: badge.info.leader ? Design.Icons.commander : Design.Icons.unitGlyph(badge.info.type || "")
                color: Design.Theme.limewash
                style: Text.Outline
                styleColor: Design.Theme.limewashEdge
                font.pixelSize: Math.round(badge.size * 0.75)
                font.bold: true
            }
        }
    }

    Repeater {
        model: marks.captures.length
        delegate: FieldLabel {
            required property int index
            readonly property var info: marks.captures[index] || ({})
            readonly property var anchor: marks.project(info.point)
            objectName: "buildingCaptureProgress"
            visible: !!anchor
            x: anchor ? anchor.x - width / 2 : 0
            y: anchor ? anchor.y - height : 0
            text: (info.blocked ? qsTr("Blocked %1%") : qsTr("Capture %1%")).arg(Math.floor(100 * (info.ratio || 0)))

            Rectangle {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                height: Math.max(3, 4 * marks.scaleUnit)
                width: parent.width * (parent.info.ratio || 0)
                color: parent.info.colour || Design.Theme.ochre
                border.color: Design.Theme.limewash
            }
        }
    }
}
