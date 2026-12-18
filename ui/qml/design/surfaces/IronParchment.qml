import QtQuick 2.15
import ".." as Design

// A slip of aged parchment for anything written to be read: a tooltip, a note,
// a dispatch. The edge is deckled, not ruled, and darkens where the sheet has
// been handled; the writing on it is ink (Design.Theme.ink), not interface text.
Canvas {
    id: root

    property real deckle: Design.A11y.scaled(2)
    readonly property string texture: Design.Theme.parchmentTexture

    renderStrategy: Canvas.Immediate
    Accessible.ignored: true

    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onImageLoaded: requestPaint()
    Component.onCompleted: loadImage(texture)

    function edge(ctx) {
        // A fixed-seed walk round the sheet, so the same slip keeps its edge.
        var seed = 17;
        function rnd() {
            seed = (seed * 9301 + 49297) % 233280;
            return seed / 233280;
        }
        var w = width, h = height, d = root.deckle, step = 7;
        ctx.beginPath();
        ctx.moveTo(d, d);
        for (var x = d; x < w - d; x += step)
            ctx.lineTo(x, d * rnd());
        for (var y = d; y < h - d; y += step)
            ctx.lineTo(w - d * rnd(), y);
        for (x = w - d; x > d; x -= step)
            ctx.lineTo(x, h - d * rnd());
        for (y = h - d; y > d; y -= step)
            ctx.lineTo(d * rnd(), y);
        ctx.closePath();
    }

    onPaint: {
        var ctx = getContext("2d");
        ctx.reset();
        if (width < 4 || height < 4)
            return;
        var hc = Design.Theme.highContrast;
        edge(ctx);
        if (!hc && isImageLoaded(root.texture))
            ctx.fillStyle = ctx.createPattern(root.texture, "repeat");
        else
            ctx.fillStyle = Design.Theme.parchment;
        ctx.fill();
        if (hc)
            return;
        // Handling darkens the margins of a sheet.
        ctx.save();
        edge(ctx);
        ctx.clip();
        var burn = Math.min(width, height) * 0.35;
        ctx.lineWidth = Math.max(6, Math.min(18, burn));
        ctx.strokeStyle = Qt.rgba(0.35, 0.22, 0.10, 0.22);
        edge(ctx);
        ctx.stroke();
        ctx.restore();
        ctx.lineWidth = 1;
        ctx.strokeStyle = Qt.rgba(0.22, 0.13, 0.06, 0.75);
        edge(ctx);
        ctx.stroke();
    }
}
