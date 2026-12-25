import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The minimap's one way to say "look here": a wedge whose point touches the place.
// Nothing else on the map has this shape. White is news, which drops in and is gone
// after a while. Ochre is a task, which stays until it is done.
Item {
    id: mark

    // One pixel of a minimap that is 216 pixels wide.
    property real unit: 1
    property bool task: false
    // For the tasks that are not the next one.
    property bool small: false
    // For a post or a wagon that is lost.
    property bool lost: false
    // It falls into its place when it appears.
    property bool dropping: false
    // It hops until somebody answers.
    property bool calling: false

    readonly property color rim: "#1f1a1c"
    readonly property color core: mark.lost ? "#a89c8c" : (mark.task ? "#f2b22c" : "#fffcf2")
    readonly property real size: mark.unit * (mark.small ? 0.72 : 1)

    // How high it hangs above its place.
    property real height_above: 0

    Canvas {
        id: wedge

        readonly property real rimWidth: 1.7 * mark.size

        x: -width / 2
        y: -height - mark.height_above
        width: Math.ceil(7.6 * mark.size) * 2
        height: Math.ceil(15.4 * mark.size)
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            var ctx = getContext("2d");
            ctx.reset();
            ctx.beginPath();
            ctx.moveTo(width / 2 - 5.4 * mark.size, wedge.rimWidth);
            ctx.lineTo(width / 2 + 5.4 * mark.size, wedge.rimWidth);
            ctx.lineTo(width / 2, height - wedge.rimWidth);
            ctx.closePath();
            ctx.lineJoin = "round";
            ctx.lineWidth = 2 * wedge.rimWidth;
            ctx.strokeStyle = mark.rim;
            ctx.stroke();
            ctx.fillStyle = mark.core;
            ctx.fill();
        }

        Connections {
            function onCoreChanged() {
                wedge.requestPaint();
            }

            target: mark
        }
    }

    NumberAnimation on height_above  {
        running: mark.dropping && !Design.A11y.reducedMotion
        from: 22 * mark.unit
        to: 0
        duration: 260
        easing.type: Easing.InQuad
    }

    SequentialAnimation {
        running: mark.calling && !Design.A11y.reducedMotion
        loops: Animation.Infinite

        PauseAnimation {
            duration: 1100
        }

        NumberAnimation {
            target: mark
            property: "height_above"
            to: 7 * mark.unit
            duration: 180
            easing.type: Easing.OutQuad
        }

        NumberAnimation {
            target: mark
            property: "height_above"
            to: 0
            duration: 160
            easing.type: Easing.InQuad
        }
    }
}
