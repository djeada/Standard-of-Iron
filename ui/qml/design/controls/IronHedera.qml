import QtQuick 2.15
import ".." as Design

// The hedera: the ivy leaf Roman stonecutters set between words and at the head
// of a line. The interface uses it as its one pointer, the mark beside whatever
// is chosen in a list, so "this one" reads the same on every screen.
Canvas {
    id: root

    property color color: Design.Theme.accent
    property bool lit: true

    implicitWidth: Design.A11y.scaled(16)
    implicitHeight: Design.A11y.scaled(12)
    renderStrategy: Canvas.Immediate
    Accessible.ignored: true

    onColorChanged: requestPaint()
    onLitChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    transform: Scale {
        origin.x: root.width / 2
        xScale: Design.Icons.mirrored ? -1 : 1
    }

    onPaint: {
        var ctx = getContext("2d");
        ctx.reset();
        var w = width, h = height;
        if (w < 2 || h < 2)
            return;
        function P(x, y) {
            return [x * w, y * h];
        }
        // A heart-shaped leaf lying on its side: point to the right, two
        // full lobes meeting at a notch on the left, a vein down the middle.
        var tip = P(1.0, 0.5), notch = P(0.30, 0.5);
        ctx.beginPath();
        ctx.moveTo(tip[0], tip[1]);
        ctx.bezierCurveTo(0.74 * w, 0.36 * h, 0.58 * w, 0.02 * h, 0.34 * w, 0.02 * h);
        ctx.bezierCurveTo(0.12 * w, 0.02 * h, 0.12 * w, 0.40 * h, notch[0], notch[1]);
        ctx.bezierCurveTo(0.12 * w, 0.60 * h, 0.12 * w, 0.98 * h, 0.34 * w, 0.98 * h);
        ctx.bezierCurveTo(0.58 * w, 0.98 * h, 0.74 * w, 0.64 * h, tip[0], tip[1]);
        ctx.closePath();
        var g = ctx.createLinearGradient(0, 0, 0, h);
        g.addColorStop(0, Qt.lighter(root.color, root.lit ? 1.3 : 1.0));
        g.addColorStop(0.55, root.color);
        g.addColorStop(1, Qt.darker(root.color, 1.5));
        ctx.fillStyle = g;
        ctx.fill();
        ctx.lineWidth = 1;
        ctx.strokeStyle = Qt.rgba(0, 0, 0, 0.6);
        ctx.stroke();
        ctx.beginPath();
        ctx.moveTo(notch[0] + 1, notch[1]);
        ctx.lineTo(tip[0] - 2, tip[1]);
        ctx.lineWidth = Math.max(1, h * 0.07);
        ctx.strokeStyle = Qt.rgba(0, 0, 0, 0.45);
        ctx.stroke();
        // The curled stalk the leaf hangs from.
        ctx.beginPath();
        ctx.moveTo(notch[0], notch[1]);
        ctx.bezierCurveTo(0.18 * w, 0.50 * h, 0.04 * w, 0.30 * h, 0.03 * w, 0.62 * h);
        ctx.lineWidth = Math.max(1.2, h * 0.1);
        ctx.strokeStyle = root.color;
        ctx.stroke();
    }
}
