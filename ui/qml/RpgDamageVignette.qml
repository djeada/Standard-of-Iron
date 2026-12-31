import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// Where the last blow came from. The lit edge sits on the side of the
// screen the blow arrived from: ahead is the top, behind is the bottom.
// Damage nobody struck (fire, poison) has no side and lights every edge.
Item {
    id: damageVignette

    required property var hud

    function clear() {
        damageDecay.stop();
        opacity = 0;
    }

    property real bearing: 0.0
    property bool sided: true
    property color tint: hud.ember
    // How far in from the edge the light reaches, as a share of the way to
    // the centre. A blow from one side may reach deep; light on every edge
    // at once has to stay thin or it covers the fight, and so has light from ahead,
    // where the man who struck stands in plain sight.
    readonly property bool fromAhead: sided && Math.cos(bearing * Math.PI / 180) > 0.64
    readonly property real depth: sided && !fromAhead ? 0.48 : 0.24
    readonly property real reach: Math.sqrt(width * width + height * height)

    // Lights the edge for a hit of `strength` 0..1. The newest blow always
    // shows, because where the danger is now matters most. Damage nobody
    // struck only shows when it is the stronger, so the tick of a burn
    // cannot wipe out where the blow before it came from.
    function flash(fromOneSide, fromBearing, colour, strength) {
        var level = Math.min(1.0, strength) * Design.A11y.screenEffectIntensity;
        if (level <= 0.0 || (!fromOneSide && level < opacity))
            return;
        damageDecay.stop();
        sided = fromOneSide;
        bearing = fromBearing;
        tint = colour;
        opacity = level;
        damageDecay.restart();
    }

    // How far the screen's edge lies from its centre along a bearing, as a
    // share of `reach`.
    function edge(angle) {
        var radians = angle * Math.PI / 180;
        var up = Math.abs(Math.cos(radians));
        var across = Math.abs(Math.sin(radians));
        return Math.min(up > 0.001 ? height / 2 / up : reach, across > 0.001 ? width / 2 / across : reach) / reach;
    }

    objectName: "rpgBlowVignette"
    anchors.fill: parent
    opacity: 0.0
    visible: opacity > 0.0
    clip: true

    Repeater {
        model: damageVignette.sided ? [0] : [0, 90, 180, 270]

        delegate: Rectangle {
            id: litEdge

            required property int modelData
            readonly property real edge: damageVignette.edge(rotation)

            objectName: "rpgBlowVignetteEdge"
            anchors.centerIn: parent
            width: damageVignette.reach
            height: damageVignette.reach
            rotation: damageVignette.bearing + modelData
            gradient: Gradient {
                GradientStop {
                    position: 0.0
                    color: hud.shade(damageVignette.tint, 0.72)
                }
                GradientStop {
                    position: 0.5 - litEdge.edge
                    color: hud.shade(damageVignette.tint, 0.72)
                }
                GradientStop {
                    position: 0.5 - litEdge.edge * (1.0 - damageVignette.depth)
                    color: hud.shade(damageVignette.tint, 0.0)
                }
                GradientStop {
                    position: 1.0
                    color: hud.shade(damageVignette.tint, 0.0)
                }
            }
        }
    }

    NumberAnimation {
        id: damageDecay
        target: damageVignette
        property: "opacity"
        to: 0.0
        duration: 420
        easing.type: Easing.OutQuad
    }
}
