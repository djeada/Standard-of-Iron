import QtQuick 2.15

// A commander's weapon seen flat from the side. `icon.parts` are the outlines
// of the parts the weapon in his hand is forged from, one unit long and lying
// along x, so the picture in the pack is that weapon.
Canvas {
    id: root

    property var icon: ({})
    property bool dimmed: false
    property real glowStrength: 1.0

    readonly property var parts: icon && icon.parts !== undefined ? icon.parts : []
    readonly property string glowColor: icon && icon.glow !== undefined ? String(icon.glow) : ""

    function shade(color, factor) {
        var c = Qt.color(color);
        return Qt.rgba(Math.min(1, c.r * factor), Math.min(1, c.g * factor), Math.min(1, c.b * factor), 1.0);
    }

    function drawPart(ctx, part, span) {
        var points = part.points;
        var top = 0;
        var bottom = 0;
        ctx.beginPath();
        for (var i = 0; i + 1 < points.length; i += 2) {
            var y = points[i + 1] * span;
            top = i === 0 ? y : Math.min(top, y);
            bottom = i === 0 ? y : Math.max(bottom, y);
            if (i === 0)
                ctx.moveTo(points[i] * span, y);
            else
                ctx.lineTo(points[i] * span, y);
        }
        ctx.closePath();
        // Light falls from above, as on the models.
        var light = ctx.createLinearGradient(0, top, 0, bottom);
        light.addColorStop(0.0, shade(part.color, 1.4));
        light.addColorStop(0.48, shade(part.color, 1.05));
        light.addColorStop(0.52, shade(part.color, 0.85));
        light.addColorStop(1.0, shade(part.color, 0.6));
        ctx.fillStyle = light;
        ctx.fill();
        ctx.strokeStyle = shade(part.color, 0.45);
        ctx.lineWidth = 1;
        ctx.stroke();
    }

    onIconChanged: requestPaint()
    onDimmedChanged: requestPaint()
    onGlowStrengthChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    antialiasing: true

    onPaint: {
        var ctx = getContext("2d");
        ctx.reset();
        if (width <= 0 || height <= 0)
            return;
        var span = Math.sqrt(width * width + height * height) * 0.76;
        ctx.globalAlpha = root.dimmed ? 0.45 : 1.0;
        ctx.lineJoin = "round";
        ctx.translate(width / 2, height / 2);
        // Weapons lie on the diagonal, point up and to the right, as they hang
        // on an armoury wall.
        ctx.rotate(-Math.PI / 4);
        if (root.glowColor.length > 0 && !root.dimmed) {
            ctx.shadowColor = root.glowColor;
            ctx.shadowBlur = span * 0.09 * root.glowStrength;
        }
        for (var i = 0; i < root.parts.length; ++i)
            drawPart(ctx, root.parts[i], span);
    }
}
