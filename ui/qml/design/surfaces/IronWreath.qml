import QtQuick 2.15
import ".." as Design

// Draw once at the crest's size. The crest itself can move without repainting the leaves.
Canvas {
    id: wreath

    readonly property color gold: Design.Theme.accent
    readonly property color shine: Design.Theme.focus
    readonly property color bronze: Design.Theme.borderSubtle
    readonly property color shade: Design.Theme.backgroundDeep

    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onGoldChanged: requestPaint()
    onShineChanged: requestPaint()
    onBronzeChanged: requestPaint()
    onShadeChanged: requestPaint()

    function leaf(ctx, angle, length, breadth) {
        ctx.save();
        ctx.rotate(angle);
        ctx.scale(length, breadth);
        // Two differently lit facets share a curved central vein.
        ctx.fillStyle = wreath.shine;
        ctx.beginPath();
        ctx.moveTo(0, 0);
        ctx.bezierCurveTo(0.24, -0.88, 0.58, -1.1, 1, -0.35);
        ctx.quadraticCurveTo(0.52, -0.42, 0, 0);
        ctx.fill();
        ctx.fillStyle = wreath.bronze;
        ctx.beginPath();
        ctx.moveTo(0, 0);
        ctx.quadraticCurveTo(0.52, -0.42, 1, -0.35);
        ctx.bezierCurveTo(0.68, 0.46, 0.26, 0.72, 0, 0);
        ctx.fill();
        ctx.restore();
    }

    onPaint: {
        var ctx = getContext("2d");
        ctx.reset();
        var scale = Math.min(width, height) / 400;
        ctx.translate(width / 2, height / 2);
        ctx.scale(scale, scale);
        var patina = ctx.createRadialGradient(0, 0, 96, 0, 0, 198);
        patina.addColorStop(0, Qt.alpha(shade, 0.26));
        patina.addColorStop(0.76, Qt.alpha(shade, 0.69));
        patina.addColorStop(1, "transparent");
        ctx.fillStyle = patina;
        ctx.fillRect(-200, -200, 400, 400);
        ctx.strokeStyle = bronze;
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.arc(0, 0, 155, 0, 2 * Math.PI);
        ctx.stroke();
        ctx.fillStyle = gold;
        for (var bead = 0; bead < 108; ++bead) {
            ctx.rotate(Math.PI / 54);
            ctx.beginPath();
            ctx.arc(0, 159, bead % 3 === 0 ? 1.6 : 0.8, 0, 2 * Math.PI);
            ctx.fill();
        }
        for (var side = 0; side < 2; ++side) {
            ctx.save();
            ctx.scale(side ? -1 : 1, 1);
            ctx.strokeStyle = gold;
            ctx.lineWidth = 2;
            ctx.beginPath();
            ctx.arc(0, 0, 173, -1.08, 1.65);
            ctx.stroke();
            for (var i = 0; i < 17; ++i) {
                var angle = 0.055 + i * 0.155;
                var length = 30 + 8 * Math.sin(angle);
                ctx.save();
                ctx.rotate(-angle);
                ctx.translate(0, 173);
                leaf(ctx, 0.46, length, 9);
                leaf(ctx, -0.27, length * 0.88, 8);
                ctx.restore();
            }
            ctx.restore();
        }
        // A faceted eight-point rosette closes the two branches.
        ctx.translate(0, 173);
        for (var ray = 0; ray < 8; ++ray) {
            ctx.rotate(Math.PI / 4);
            ctx.fillStyle = ray % 2 === 0 ? shine : gold;
            ctx.beginPath();
            ctx.moveTo(-4, 0);
            ctx.lineTo(0, ray % 2 === 0 ? 18 : 12);
            ctx.lineTo(4, 0);
            ctx.fill();
        }
        ctx.fillStyle = shade;
        ctx.beginPath();
        ctx.arc(0, 0, 4, 0, 2 * Math.PI);
        ctx.fill();
    }
}
