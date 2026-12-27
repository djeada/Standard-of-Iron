import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The marks that the match itself puts on the minimap.
Item {
    id: overlayRoot

    property var minimap: null
    property real paintedW: 0
    property real paintedH: 0

    readonly property bool placeable: overlayRoot.paintedW > 0 && overlayRoot.paintedH > 0
    readonly property real unit: overlayRoot.paintedW / 216
    readonly property int maxBlips: 4
    // News from closer together than this share of the map is one piece of news.
    readonly property real sameNews: 0.1
    readonly property color lightRim: "#fffcf2"
    readonly property color darkRim: "#1f1a1c"
    readonly property color selected: "#ffdd5c"

    function mapX(nx) {
        return ((overlayRoot.width - overlayRoot.paintedW) / 2) + nx * overlayRoot.paintedW;
    }

    function mapY(ny) {
        return ((overlayRoot.height - overlayRoot.paintedH) / 2) + ny * overlayRoot.paintedH;
    }

    anchors.fill: parent

    ListModel {
        id: blipModel
    }

    Connections {
        function onEvent_blip(nx, ny, kind, relation, lifetime_seconds) {
            for (var i = 0; i < blipModel.count; ++i) {
                var known = blipModel.get(i);
                if (Math.hypot(known.nx - nx, known.ny - ny) < overlayRoot.sameNews) {
                    blipModel.setProperty(i, "reports", known.reports + 1);
                    return;
                }
            }
            while (blipModel.count >= overlayRoot.maxBlips)
                blipModel.remove(0);
            blipModel.append({
                    "nx": nx,
                    "ny": ny,
                    "reports": 1,
                    "lifetimeMs": Math.max(300, lifetime_seconds * 1000)
                });
        }

        target: overlayRoot.minimap
    }

    // Tombs and gold veins, as standing stones. Like everything on this map they have a
    // light edge when they are safe and a dark one when they are not.
    Repeater {
        id: landmarkPins

        model: overlayRoot.minimap ? overlayRoot.minimap.landmarks.length : 0

        delegate: Rectangle {
            id: landmarkPin

            required property int index
            readonly property var pin: overlayRoot.minimap.landmarks[index] || ({})
            readonly property string state_id: pin.state || "dormant"
            readonly property bool safe: state_id === "owned" || state_id === "cleared"
            readonly property bool awake: state_id === "enemy" || state_id === "awakened" || state_id === "exposed"

            visible: overlayRoot.placeable
            x: Math.round(overlayRoot.mapX(pin.nx || 0) - width / 2)
            y: Math.round(overlayRoot.mapY(pin.ny || 0) - height / 2)
            z: 9
            width: Math.round(8 * overlayRoot.unit)
            height: Math.round(12 * overlayRoot.unit)
            color: awake ? "#c4313b" : ((pin.kind || "") === "gold_vein" ? "#d9a83c" : "#706084")
            border.width: Math.max(1, Math.round(1.5 * overlayRoot.unit))
            border.color: safe ? overlayRoot.lightRim : overlayRoot.darkRim
        }
    }

    // Where the mission sends the player next.
    MinimapMark {
        id: objectivePin

        readonly property bool wanted: overlayRoot.minimap ? overlayRoot.minimap.has_objective === true : false

        objectName: "objectivePin"
        visible: overlayRoot.placeable && objectivePin.wanted
        x: objectivePin.wanted ? overlayRoot.mapX(overlayRoot.minimap.objective.x) : 0
        y: objectivePin.wanted ? overlayRoot.mapY(overlayRoot.minimap.objective.y) : 0
        z: 12
        unit: overlayRoot.unit
        task: true
    }

    // An ally asks for help. The mark hops until the player has promised it.
    Repeater {
        id: allyMarkerPins

        model: overlayRoot.minimap ? overlayRoot.minimap.ally_markers.length : 0

        delegate: MinimapMark {
            required property int index
            readonly property var pin: overlayRoot.minimap.ally_markers[index] || ({})

            objectName: "allyCallMarker"
            visible: overlayRoot.placeable
            x: overlayRoot.mapX(pin.nx || 0)
            y: overlayRoot.mapY(pin.ny || 0)
            z: 13
            unit: overlayRoot.unit
            calling: !pin.pledged
        }
    }

    // Where the selected troops are going: a small flag in the colour of their edge.
    Repeater {
        id: destinationPins

        model: overlayRoot.minimap ? overlayRoot.minimap.destinations.length : 0

        delegate: Item {
            id: destinationPin

            required property int index
            readonly property var pin: overlayRoot.minimap.destinations[index] || ({})
            readonly property real pole: Math.max(1, Math.round(1.4 * overlayRoot.unit))

            visible: overlayRoot.placeable
            x: Math.round(overlayRoot.mapX(pin.nx || 0))
            y: Math.round(overlayRoot.mapY(pin.ny || 0))
            z: 11

            Rectangle {
                y: -height
                width: destinationPin.pole
                height: Math.round(11 * overlayRoot.unit)
                color: overlayRoot.darkRim
            }

            Rectangle {
                y: -Math.round(11 * overlayRoot.unit)
                width: Math.round(8 * overlayRoot.unit)
                height: Math.round(6 * overlayRoot.unit)
                color: overlayRoot.selected
                border.width: destinationPin.pole
                border.color: overlayRoot.darkRim
            }
        }
    }

    Repeater {
        id: eventBlips

        model: blipModel

        delegate: MinimapMark {
            id: blip

            required property int index
            required property real nx
            required property real ny
            required property int reports
            required property real lifetimeMs

            function retire() {
                if (blip.index >= 0 && blip.index < blipModel.count)
                    blipModel.remove(blip.index);
            }

            visible: overlayRoot.placeable
            x: overlayRoot.mapX(nx)
            y: overlayRoot.mapY(ny)
            z: 15
            unit: overlayRoot.unit
            dropping: true
            onReportsChanged: life.restart()

            SequentialAnimation {
                id: life

                running: true

                PropertyAction {
                    target: blip
                    property: "opacity"
                    value: 1
                }

                PauseAnimation {
                    duration: blip.lifetimeMs
                }

                NumberAnimation {
                    target: blip
                    property: "opacity"
                    to: 0
                    duration: 400
                }

                ScriptAction {
                    script: blip.retire()
                }
            }
        }
    }
}
