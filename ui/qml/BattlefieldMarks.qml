import QtQuick 2.15
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0 as Design

// Marks over distant companies, over a building that is being taken and over a cursed
// vein. The simulation is asked ten times a second. The projector moves the last answer
// along with the camera, and stands still while there is nothing to move.
Item {
    id: marks

    required property var orders
    required property var projector
    property var sample: ({})
    readonly property var commander: sample.commander || ({})
    readonly property bool banners: Core.UiPreferences.unitBanners
    readonly property real scaleUnit: Math.max(0.9, Math.min(1.5, height / 900)) * Design.A11y.uiScale
    readonly property bool active: visible && !!orders && !!orders.battlefield_marks
    readonly property var units: sample.units || []
    readonly property var captures: sample.captures || []
    readonly property var veins: sample.veins || []
    readonly property bool tracking: units.length + captures.length + veins.length > 0

    enabled: false
    Accessible.ignored: true
    clip: true
    onActiveChanged: {
        if (!active)
            sample = {};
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

    function project(point) {
        if (!point || !projector || !visible)
            return null;
        projector.tick;
        return projector.project(point.x, point.y, point.z);
    }

    // A few words over a place on the field, on the pixel so that they stay sharp.
    component FieldNote: Inscription {
        required property var place
        readonly property var anchor: marks.project(place)

        visible: !!anchor
        x: anchor ? Math.round(anchor.x - width / 2) : 0
        font.pixelSize: Design.Typography.caption
    }

    Repeater {
        model: marks.veins.length

        delegate: FieldNote {
            required property int index
            readonly property var info: marks.veins[index] || ({})

            objectName: "veinPayout"
            place: info.point
            y: anchor ? Math.round(anchor.y) + 8 : 0
            text: !info.seconds ? qsTr("Cursed gold") : info.own ? qsTr("+%1 gold in %2s · −%3 HP inside").arg(info.gold).arg(info.seconds).arg(info.damage) : qsTr("Gold in %1s").arg(info.seconds)
        }
    }

    // One mark to a spot: in close fighting they would only cover one another.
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
    // Marks come and go with every step of the camera. Those not needed now wait.
    property int kept: 0
    onDisplayedChanged: kept = tracking ? Math.max(kept, displayed.length) : 0

    Repeater {
        model: marks.kept

        delegate: Item {
            id: badge

            required property int index
            readonly property var entry: marks.displayed[index]
            readonly property var info: entry ? entry.unit : ({})
            readonly property bool enemy: info.enemy === true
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
                rotation: badge.enemy ? 45 : 0
                border.color: Design.Theme.limewash

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 2
                    color: badge.info.colour || Design.Theme.limewash
                }
            }

            // The crossbar of a standard, reduced to its bronze tip on a diamond.
            Rectangle {
                visible: badge.detailed
                anchors.horizontalCenter: parent.horizontalCenter
                y: -Math.round(badge.size * (badge.enemy ? 0.8 : 0.5) + height / 2)
                width: badge.enemy ? height : Math.round(badge.size * 1.4)
                height: Math.max(4, Math.round(badge.size * (badge.enemy ? 0.3 : 0.2)))
                rotation: badge.enemy ? 45 : 0
                color: Design.Theme.ochre
                border.color: Design.Theme.limewashEdge
            }

            Text {
                anchors.centerIn: parent
                visible: badge.detailed
                text: badge.info.leader ? Design.Icons.commander : Design.Icons.unitGlyph(badge.info.type || "")
                color: Design.Theme.limewash
                style: Text.Outline
                styleColor: Design.Theme.limewashEdge
                font.family: Design.Typography.family
                font.pixelSize: Math.round(badge.size * 0.75)
                font.bold: true
            }
        }
    }

    Repeater {
        model: marks.captures.length

        delegate: FieldNote {
            id: note

            required property int index
            readonly property var info: marks.captures[index] || ({})

            objectName: "buildingCaptureProgress"
            place: info.point
            y: anchor ? Math.round(anchor.y - height) : 0
            text: (info.blocked ? qsTr("Blocked %1%") : qsTr("Capture %1%")).arg(Math.floor(100 * (info.ratio || 0)))

            Rectangle {
                anchors.top: parent.bottom
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.max(note.contentWidth, Design.A11y.scaled(88))
                height: Design.A11y.scaled(6)
                color: Design.Theme.limewashEdge

                Rectangle {
                    x: 1
                    y: 1
                    height: parent.height - 2
                    width: (parent.width - 2) * (note.info.ratio || 0)
                    color: note.info.colour || Design.Theme.ochre
                }
            }
        }
    }
}
