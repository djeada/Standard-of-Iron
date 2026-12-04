import QtQuick 2.15
import ".." as Design

// Narrow strips keep the engraved border independent of the panel's pixel area.
Item {
    id: root

    readonly property color brass: Design.Theme.borderStrong
    readonly property color light: Design.Theme.focus
    readonly property color recess: Design.Theme.backgroundDeep

    Rectangle {
        anchors.fill: parent
        anchors.margins: 2
        color: "transparent"
        border.color: root.brass
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 7
        color: "transparent"
        border.color: root.brass
        opacity: 0.5
    }

    Repeater {
        model: 2

        delegate: Canvas {
            required property int index

            readonly property color brass: root.brass
            readonly property color light: root.light
            readonly property color recess: root.recess

            width: root.width
            height: 18
            y: index === 0 ? 0 : root.height - height
            rotation: index * 180
            onWidthChanged: requestPaint()
            onBrassChanged: requestPaint()
            onLightChanged: requestPaint()
            onRecessChanged: requestPaint()
            onPaint: {
                var ctx = getContext("2d");
                ctx.reset();
                var gilding = ctx.createLinearGradient(0, 0, 0, height);
                gilding.addColorStop(0, brass);
                gilding.addColorStop(0.24, light);
                gilding.addColorStop(0.55, brass);
                gilding.addColorStop(1, recess);
                ctx.fillStyle = gilding;
                ctx.fillRect(2, 2, width - 4, 2);
                // Two short runs of Greek key meet a recessed central boss.
                var count = Math.min(7, Math.floor((width / 2 - 30) / 14));
                for (var side = 0; side < 2; ++side) {
                    ctx.save();
                    ctx.translate(width / 2, 0);
                    ctx.scale(side ? -1 : 1, 1);
                    ctx.fillStyle = recess;
                    ctx.fillRect(7, 1, count * 14 + 4, 12);
                    ctx.strokeStyle = gilding;
                    ctx.lineWidth = 1.4;
                    ctx.beginPath();
                    ctx.moveTo(9, 11);
                    for (var i = 0; i < count; ++i) {
                        var x = 9 + i * 14;
                        ctx.lineTo(x, 3);
                        ctx.lineTo(x + 10, 3);
                        ctx.lineTo(x + 10, 8);
                        ctx.lineTo(x + 6, 8);
                        ctx.lineTo(x + 6, 6);
                        ctx.moveTo(x + 3, 6);
                        ctx.lineTo(x + 3, 11);
                        ctx.lineTo(x + 14, 11);
                    }
                    ctx.stroke();
                    ctx.restore();
                }
                for (var center of [9, width / 2, width - 9]) {
                    ctx.save();
                    ctx.translate(center, 8);
                    ctx.rotate(Math.PI / 4);
                    ctx.fillStyle = gilding;
                    ctx.fillRect(-5.5, -5.5, 11, 11);
                    ctx.fillStyle = recess;
                    ctx.fillRect(-3.5, -3.5, 7, 7);
                    ctx.fillStyle = light;
                    ctx.fillRect(-1.5, -1.5, 3, 3);
                    ctx.restore();
                }
            }
        }
    }
}
