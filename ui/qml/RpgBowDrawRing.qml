import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

RpgPassing {
    id: drawRing
    objectName: "rpgBowDrawRing"

    required property var hud

    anchors.centerIn: parent
    width: hud.scaled(84)
    height: width
    says: hud.bowDrawing ? {
        "progress": Math.max(0.0, Math.min(1.0, Number(hud.status_value("bow_draw_progress", 0.0)))),
        "full": hud.bowFullDraw,
        "strained": hud.bowStrained
    } : null

    Canvas {
        anchors.fill: parent
        antialiasing: true

        readonly property real progress: drawRing.said.progress || 0
        readonly property color ringColor: drawRing.said.strained ? hud.ember : (drawRing.said.full ? hud.bronzeBright : hud.shade(hud.bone, 0.85))

        onProgressChanged: requestPaint()
        onRingColorChanged: requestPaint()
        onVisibleChanged: requestPaint()

        onPaint: {
            var ctx = getContext("2d");
            ctx.reset();
            var cx = width / 2;
            var cy = height / 2;
            var radius = width / 2 - hud.scaled(4);
            var start = -Math.PI / 2;
            ctx.lineWidth = Math.max(2, hud.scaled(3));
            ctx.strokeStyle = Qt.rgba(0, 0, 0, 0.35);
            ctx.beginPath();
            ctx.arc(cx, cy, radius, 0, 2 * Math.PI);
            ctx.stroke();
            if (progress <= 0.0)
                return;
            ctx.strokeStyle = ringColor;
            ctx.lineCap = "round";
            ctx.beginPath();
            ctx.arc(cx, cy, radius, start, start + progress * 2 * Math.PI);
            ctx.stroke();
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: parent.width + hud.scaled(10)
        height: width
        radius: width / 2
        color: "transparent"
        border.width: Design.Metrics.borderFocus
        border.color: hud.bronzeBright
        visible: drawRing.said.full === true
        opacity: 0.35 + 0.35 * hud.slowPulse
    }
}
