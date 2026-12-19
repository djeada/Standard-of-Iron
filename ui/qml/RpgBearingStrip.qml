import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

Item {
    id: root

    property var bearings: []
    property string focusName: ""
    property string district: ""
    readonly property var districtNames: ({
            "emporium_quay": qsTr("Emporium quay"),
            "porta_navalis_vault": qsTr("Porta Navalis"),
            "forum_boarium": qsTr("Forum Boarium"),
            "forum_romanum": qsTr("Forum Romanum"),
            "imperial_fora": qsTr("Imperial Fora"),
            "colosseum_west_tunnel": qsTr("Colosseum · West tunnel"),
            "colosseum_east_tunnel": qsTr("Colosseum · East tunnel"),
            "colosseum_north_tunnel": qsTr("Colosseum · North tunnel"),
            "colosseum_south_tunnel": qsTr("Colosseum · South tunnel"),
            "colosseum_bowl": qsTr("Colosseum"),
            "capitoline_precinct": qsTr("Capitoline precinct"),
            "circus_drill": qsTr("Circus drill ground"),
            "legion_camp": qsTr("Legion camp"),
            "castra_garrison": qsTr("Castra garrison"),
            "sallust_garden": qsTr("Gardens of Sallust"),
            "maecenas_garden": qsTr("Gardens of Maecenas"),
            "lucullus_garden": qsTr("Gardens of Lucullus"),
            "palatine_garden": qsTr("Palatine gardens"),
            "caesar_garden": qsTr("Gardens of Caesar"),
            "ostia_portus": qsTr("Port of Ostia"),
            "merchant_harbour": qsTr("Merchant harbour"),
            "cothon_harbour": qsTr("Cothon harbour"),
            "carthage_agora": qsTr("Agora of Carthage"),
            "carthage_bazaar": qsTr("Bazaar of Carthage"),
            "elephant_yard": qsTr("Elephant yard"),
            "byrsa_precinct": qsTr("Byrsa"),
            "tophet_precinct": qsTr("Tophet"),
            "megara_oasis": qsTr("Megara oasis"),
            "garden_of_tanit": qsTr("Garden of Tanit"),
            "megara_water_gardens": qsTr("Water gardens of Megara"),
            "isthmus_garrison": qsTr("Isthmus garrison")
        })
    readonly property string districtName: districtNames[district] || ""

    // Announce a district once on arrival. A target directly ahead keeps
    // priority over the street name.
    onDistrictNameChanged: {
        if (districtName.length > 0)
            arrival.restart();
        else
            arrival.stop();
    }

    Timer {
        id: arrival
        interval: 4500
    }

    property real viewYaw: 0
    property real unit: 1.0
    property real fontPixels: 12

    readonly property real halfSpanDegrees: 90
    readonly property real pixelsPerDegree: (width * 0.5 - root.edgeInset) / halfSpanDegrees
    readonly property real edgeInset: Math.round(14 * unit)
    readonly property color plate: Design.Theme.backgroundDeep
    readonly property color bronze: Design.Theme.accent
    readonly property color bone: Design.Theme.textPrimary
    readonly property color ember: Design.Theme.danger

    readonly property int captionIndex: {
        var best = -1;
        var bestOff = 9.0;
        for (var i = 0; i < bearings.length; ++i) {
            var off = Math.abs(Number(bearings[i].bearing));
            var reach = bearings[i].kind === "enemy_commander" ? 14.0 : 9.0;
            if (off < reach && off < bestOff + (bearings[i].kind === "enemy_commander" ? 5.0 : 0.0)) {
                best = i;
                bestOff = off;
            }
        }
        return best;
    }

    function wrap(degrees) {
        var d = degrees % 360;
        if (d > 180)
            d -= 360;
        if (d <= -180)
            d += 360;
        return d;
    }

    function glyph_for(kind) {
        switch (kind) {
        case "enemy_commander":
            return Design.Icons.commander;
        case "army":
            return Design.Icons.defense;
        case "rally":
            return Design.Icons.rally;
        case "convoy":
            return Design.Icons.deliver;
        case "market":
            return Design.Icons.unitGlyph("marketplace");
        case "objective":
            return Design.Icons.objective;
        default:
            return Design.Icons.attack;
        }
    }

    function color_for(kind) {
        switch (kind) {
        case "enemy_commander":
        case "enemy":
            return root.ember;
        case "market":
            return Design.Theme.focus;
        case "army":
        case "convoy":
        case "objective":
            return root.bronze;
        default:
            return root.bone;
        }
    }

    function caption_for(entry) {
        var metres = qsTr("%1 m").arg(Math.round(Number(entry.distance)));
        switch (entry.kind) {
        case "enemy_commander":
            return entry.label && entry.label.length > 0 ? entry.label + "  ·  " + metres : qsTr("Enemy commander") + "  ·  " + metres;
        case "army":
            return qsTr("Your army") + "  ·  " + metres;
        case "rally":
            return qsTr("Rally flag") + "  ·  " + metres;
        case "convoy":
            return qsTr("Supply convoy") + "  ·  " + metres;
        case "market":
            return qsTr("Merchant") + "  ·  " + metres;
        case "objective":
            return (entry.label || qsTr("Objective")) + "  ·  " + metres;
        default:
            return qsTr("Enemy") + "  ·  " + metres;
        }
    }

    implicitHeight: Math.round(36 * unit)

    // A graduated rule laid across the top of the view, as on a groma.
    Design.IronPlate {
        anchors.fill: parent
        fill: Design.Theme.backgroundRaised
        fillOpacity: 0.90
        chamfer: Design.Metrics.chamferSmall
    }

    Item {
        id: dial

        anchors.fill: parent
        anchors.leftMargin: root.edgeInset
        anchors.rightMargin: root.edgeInset
        clip: true

        Repeater {

            model: 24

            delegate: Rectangle {
                required property int index

                readonly property real off: -root.wrap(index * 15 - root.viewYaw)
                readonly property bool major: index % 3 === 0
                readonly property bool cardinal: index % 6 === 0

                visible: Math.abs(off) <= root.halfSpanDegrees && (!cardinal || Math.abs(off) * root.pixelsPerDegree + root.fontPixels / 2 <= dial.width / 2)
                x: dial.width * 0.5 + off * root.pixelsPerDegree - width * 0.5
                y: major ? dial.height * 0.5 - height * 0.5 : dial.height - height - Math.round(5 * root.unit)
                width: Math.max(1, Math.round((major ? 2 : 1) * root.unit))
                height: Math.round((major ? 14 : 8) * root.unit)
                color: cardinal ? "transparent" : Qt.rgba(root.bone.r, root.bone.g, root.bone.b, major ? 0.6 : 0.36)

                Text {
                    anchors.centerIn: parent
                    visible: parent.cardinal
                    // Commander yaw starts at +Z (south) and increases toward +X (east).
                    text: [qsTr("S"), qsTr("E"), qsTr("N"), qsTr("W")][Math.floor(parent.index / 6)]
                    color: root.bone
                    font.family: Design.Typography.family
                    font.pixelSize: root.fontPixels
                    font.weight: Design.Typography.bold
                }
            }
        }
    }

    // The plumb line: dead ahead.
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: Math.max(2, Math.round(3 * root.unit))
        height: Math.round(8 * root.unit)
        color: Design.Theme.focus
    }

    Repeater {
        // Keep the marks alive as the player turns. The polled list is new
        // each frame, even when only a bearing changed.
        model: root.bearings.length

        delegate: Item {
            required property int index
            readonly property var modelData: root.bearings[index] || ({
                    "bearing": 0,
                    "kind": ""
                })

            readonly property real off: Number(modelData.bearing)
            readonly property bool beyond: Math.abs(off) > root.halfSpanDegrees
            readonly property real shown: Math.max(-root.halfSpanDegrees, Math.min(root.halfSpanDegrees, off))
            readonly property bool chief: modelData.kind === "enemy_commander"

            objectName: "rpgBearingMark"

            x: root.width * 0.5 + shown * root.pixelsPerDegree - width * 0.5
            anchors.verticalCenter: root.verticalCenter
            width: Math.round((chief ? 34 : 27) * root.unit)
            height: width
            z: chief ? 3 : (modelData.kind === "enemy" ? 2 : 1)
            opacity: beyond ? 0.62 : 1.0

            Behavior on x  {
                enabled: !beyond && !Design.Motion.reducedMotion

                NumberAnimation {
                    duration: 40
                }
            }

            Text {
                anchors.centerIn: parent
                text: root.glyph_for(modelData.kind)
                color: root.color_for(modelData.kind)
                style: Text.Outline
                styleColor: root.plate
                font.family: Design.Typography.family
                font.pixelSize: Math.round(parent.width * 0.8)
            }

            Text {
                visible: beyond
                anchors.verticalCenter: parent.verticalCenter
                x: off < 0 ? -width - Math.round(1 * root.unit) : parent.width + Math.round(1 * root.unit)
                text: off < 0 ? "‹" : "›"
                color: root.color_for(modelData.kind)
                font.family: Design.Typography.family
                font.pixelSize: Math.round(parent.width * 0.8)
                font.weight: Design.Typography.bold
            }
        }
    }

    Item {
        id: caption

        objectName: "rpgBearingCaption"

        readonly property var entry: root.captionIndex >= 0 && root.captionIndex < root.bearings.length ? root.bearings[root.captionIndex] : null

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.bottom
        anchors.topMargin: Math.round(6 * root.unit)
        width: Math.min(root.width, captionLabel.implicitWidth + Math.round(18 * root.unit))
        height: captionLabel.implicitHeight + Math.round(6 * root.unit)
        opacity: entry !== null ? (!root.focusName || root.focusName !== entry.label ? 1.0 : 0.0) : (arrival.running ? 1.0 : 0.0)
        visible: opacity > 0.0

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.fast
            }
        }

        Design.IronPlate {
            anchors.fill: parent
            fill: Design.Theme.backgroundRaised
            fillOpacity: 0.90
            chamfer: Design.Metrics.chamferSmall
        }

        Text {
            id: captionLabel

            objectName: "rpgBearingCaptionLabel"

            anchors.centerIn: parent
            width: parent.width - Math.round(18 * root.unit)
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: caption.entry !== null ? root.caption_for(caption.entry) : root.districtName
            color: caption.entry !== null ? Qt.lighter(root.color_for(caption.entry.kind), 1.25) : root.bone
            font.family: Design.Typography.family
            font.pixelSize: root.fontPixels
            font.weight: Design.Typography.bold
        }
    }
}
