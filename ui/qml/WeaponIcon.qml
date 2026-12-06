import QtQuick 2.15

// A commander's weapon drawn flat from the numbers its model is built from:
// blade length, width, swell and curve; spear shaft and head; bow height,
// bend and recurve; and the colours of steel, grip and magic. The picture in
// the pack is therefore the weapon in the hand.
Canvas {
    id: root

    property var icon: ({})
    property bool dimmed: false
    property real glowStrength: 1.0

    readonly property string kind: icon && icon.kind !== undefined ? String(icon.kind) : "sword"
    readonly property string glowColor: icon && icon.glow !== undefined ? String(icon.glow) : ""

    function num(key, fallback) {
        if (!root.icon || root.icon[key] === undefined)
            return fallback;
        var value = Number(root.icon[key]);
        return isFinite(value) ? value : fallback;
    }

    function colour(key, fallback) {
        if (!root.icon || root.icon[key] === undefined || String(root.icon[key]).length === 0)
            return fallback;
        return String(root.icon[key]);
    }

    function shadeHex(hex, factor) {
        var c = Qt.color(hex);
        return Qt.rgba(Math.min(1, c.r * factor), Math.min(1, c.g * factor), Math.min(1, c.b * factor), 1.0);
    }

    function css(c) {
        return "rgba(" + Math.round(c.r * 255) + "," + Math.round(c.g * 255) + "," + Math.round(c.b * 255) + "," + c.a + ")";
    }

    function applyGlow(ctx, blur) {
        if (root.glowColor.length === 0 || root.dimmed)
            return;
        ctx.shadowColor = root.glowColor;
        ctx.shadowBlur = blur * root.glowStrength;
    }

    function clearGlow(ctx) {
        ctx.shadowColor = "transparent";
        ctx.shadowBlur = 0;
    }

    function drawSword(ctx, span) {
        var bladeLength = Math.max(0.4, num("length", 0.84));
        var gripLength = 0.17;
        var total = bladeLength + gripLength + 0.05;
        var k = span / total;
        var width = Math.max(0.05, num("width", 0.072)) * k * 1.35;
        var mid = num("mid", 1.12);
        var tip = Math.max(0.06, num("tip", 0.16));
        var taper = Math.min(0.85, Math.max(0.2, num("taper", 0.62)));
        var curve = num("curve", 0.0) * k * 0.55;
        var guardHalf = Math.max(0.05, num("guard", 0.12)) * k;
        var pommel = Math.max(0.028, num("pommel", 0.045)) * k;
        var steel = colour("primary", "#b8bac4");
        var grip = colour("secondary", "#5c3a1f");

        // Laid along the x axis, hilt at the left.
        var x0 = -span / 2;
        var guardX = x0 + gripLength * k;
        var tipX = guardX + bladeLength * k;

        // Pommel and grip, wrapped.
        ctx.fillStyle = css(shadeHex(steel, 0.78));
        ctx.beginPath();
        if (icon.hooked === true) {
            ctx.ellipse(x0 - pommel * 0.6, -pommel * 1.3, pommel * 2.0, pommel * 1.6);
        } else {
            ctx.ellipse(x0 - pommel, -pommel, pommel * 2, pommel * 2);
        }
        ctx.fill();
        var gripHalf = Math.max(2, width * 0.28);
        var gripGradient = ctx.createLinearGradient(0, -gripHalf, 0, gripHalf);
        gripGradient.addColorStop(0, css(shadeHex(grip, 1.35)));
        gripGradient.addColorStop(1, css(shadeHex(grip, 0.7)));
        ctx.fillStyle = gripGradient;
        ctx.fillRect(x0, -gripHalf, guardX - x0, gripHalf * 2);
        ctx.strokeStyle = css(shadeHex(grip, 0.5));
        ctx.lineWidth = Math.max(1, gripHalf * 0.25);
        for (var w = x0 + gripHalf; w < guardX - gripHalf * 0.5; w += gripHalf * 1.1) {
            ctx.beginPath();
            ctx.moveTo(w, -gripHalf);
            ctx.lineTo(w + gripHalf * 0.6, gripHalf);
            ctx.stroke();
        }

        // Blade: swells to `mid` at `taper`, narrows to the point, bowed by
        // its curve.
        applyGlow(ctx, span * 0.09);
        var half = width / 2;
        var swellX = guardX + (tipX - guardX) * taper;
        var bow = function (x) {
            var t = (x - guardX) / (tipX - guardX);
            return -curve * 4 * t * (1 - t);
        };
        var bladeGradient = ctx.createLinearGradient(0, -half * mid, 0, half * mid);
        bladeGradient.addColorStop(0, css(shadeHex(steel, 1.45)));
        bladeGradient.addColorStop(0.45, css(shadeHex(steel, 1.08)));
        bladeGradient.addColorStop(0.55, css(shadeHex(steel, 0.82)));
        bladeGradient.addColorStop(1, css(shadeHex(steel, 0.62)));
        ctx.fillStyle = bladeGradient;
        ctx.beginPath();
        ctx.moveTo(guardX, -half + bow(guardX));
        ctx.quadraticCurveTo((guardX + swellX) / 2, -half * mid + bow((guardX + swellX) / 2), swellX, -half * mid + bow(swellX));
        ctx.quadraticCurveTo((swellX + tipX) / 2, -half * Math.max(tip, 0.35) * mid + bow((swellX + tipX) / 2), tipX, bow(tipX) - half * tip * 0.2);
        ctx.quadraticCurveTo((swellX + tipX) / 2, half * Math.max(tip, 0.35) * mid + bow((swellX + tipX) / 2), swellX, half * mid + bow(swellX));
        ctx.quadraticCurveTo((guardX + swellX) / 2, half * mid + bow((guardX + swellX) / 2), guardX, half + bow(guardX));
        ctx.closePath();
        ctx.fill();
        clearGlow(ctx);
        // Fuller down the middle.
        ctx.strokeStyle = css(shadeHex(steel, 0.55));
        ctx.lineWidth = Math.max(1, half * 0.28);
        ctx.beginPath();
        ctx.moveTo(guardX + half, bow(guardX + half));
        ctx.quadraticCurveTo((guardX + swellX) / 2, bow((guardX + swellX) / 2), swellX + (tipX - swellX) * 0.4, bow(swellX + (tipX - swellX) * 0.4));
        ctx.stroke();

        // Guard across the blade's root.
        var guardThickness = Math.max(3, width * 0.38);
        ctx.fillStyle = css(shadeHex(steel, 0.9));
        ctx.beginPath();
        ctx.moveTo(guardX - guardThickness / 2, -guardHalf);
        ctx.lineTo(guardX + guardThickness / 2, -guardHalf * (icon.spikes === true ? 1.12 : 0.92));
        ctx.lineTo(guardX + guardThickness / 2, guardHalf * (icon.spikes === true ? 1.12 : 0.92));
        ctx.lineTo(guardX - guardThickness / 2, guardHalf);
        ctx.closePath();
        ctx.fill();
        ctx.strokeStyle = css(shadeHex(steel, 0.5));
        ctx.lineWidth = 1;
        ctx.stroke();
    }

    function drawSpear(ctx, span) {
        var length = Math.max(0.8, num("length", 1.15));
        var head = Math.max(0.1, num("head", 0.16));
        var k = span / length;
        var shaftHalf = Math.max(1.6, num("width", 0.036) * k * 0.9);
        var headLength = head * k;
        var headHalf = Math.max(shaftHalf * 2.4, headLength * 0.2);
        var steel = colour("primary", "#bfc2cc");
        var wood = colour("secondary", "#6b4a2e");
        var x0 = -span / 2;
        var socketX = x0 + span - headLength;
        var shaft = ctx.createLinearGradient(0, -shaftHalf, 0, shaftHalf);
        shaft.addColorStop(0, css(shadeHex(wood, 1.4)));
        shaft.addColorStop(1, css(shadeHex(wood, 0.65)));
        ctx.fillStyle = shaft;
        ctx.fillRect(x0, -shaftHalf, socketX - x0, shaftHalf * 2);
        // Butt spike and bindings.
        ctx.fillStyle = css(shadeHex(steel, 0.7));
        ctx.fillRect(x0 - shaftHalf * 2, -shaftHalf * 0.8, shaftHalf * 2.4, shaftHalf * 1.6);
        ctx.fillStyle = css(shadeHex(wood, 0.45));
        for (var b = 0; b < 3; ++b) {
            var bx = x0 + (socketX - x0) * (0.42 + b * 0.05);
            ctx.fillRect(bx, -shaftHalf * 1.15, shaftHalf * 0.9, shaftHalf * 2.3);
        }
        ctx.fillStyle = css(shadeHex(steel, 0.75));
        ctx.fillRect(socketX - shaftHalf * 3, -shaftHalf * 1.3, shaftHalf * 3.2, shaftHalf * 2.6);
        applyGlow(ctx, span * 0.08);
        var headGradient = ctx.createLinearGradient(0, -headHalf, 0, headHalf);
        headGradient.addColorStop(0, css(shadeHex(steel, 1.45)));
        headGradient.addColorStop(0.5, css(shadeHex(steel, 1.0)));
        headGradient.addColorStop(1, css(shadeHex(steel, 0.6)));
        ctx.fillStyle = headGradient;
        ctx.beginPath();
        ctx.moveTo(socketX, -shaftHalf);
        ctx.quadraticCurveTo(socketX + headLength * 0.35, -headHalf, socketX + headLength * 0.55, -headHalf * 0.8);
        ctx.lineTo(socketX + headLength, 0);
        ctx.lineTo(socketX + headLength * 0.55, headHalf * 0.8);
        ctx.quadraticCurveTo(socketX + headLength * 0.35, headHalf, socketX, shaftHalf);
        ctx.closePath();
        ctx.fill();
        clearGlow(ctx);
        ctx.strokeStyle = css(shadeHex(steel, 0.55));
        ctx.lineWidth = Math.max(1, shaftHalf * 0.5);
        ctx.beginPath();
        ctx.moveTo(socketX + headLength * 0.1, 0);
        ctx.lineTo(socketX + headLength * 0.85, 0);
        ctx.stroke();
    }

    function drawBow(ctx, span) {
        var height = Math.max(0.6, num("length", 1.0));
        var depth = Math.max(0.12, Math.min(0.5, num("curve", 0.25)));
        var recurve = Math.max(0, Math.min(0.8, num("recurve", 1.0) - 1.0));
        var k = span / height;
        var half = span / 2;
        var bend = depth * k * 0.9;
        var limb = Math.max(2.2, num("width", 0.07) * k * 0.55);
        var body = colour("primary", "#5a3a1e");
        var string = colour("secondary", "#d8d2bf");
        var tipBack = bend * recurve * 0.9;

        // Laid along the x axis, belly towards +y.
        ctx.strokeStyle = string;
        ctx.lineWidth = Math.max(1, limb * 0.3);
        ctx.beginPath();
        ctx.moveTo(-half, -tipBack);
        ctx.lineTo(half, -tipBack);
        ctx.stroke();
        applyGlow(ctx, span * 0.08);
        ctx.strokeStyle = css(shadeHex(body, 1.0));
        ctx.lineCap = "round";
        ctx.lineWidth = limb;
        ctx.beginPath();
        ctx.moveTo(-half, -tipBack);
        ctx.bezierCurveTo(-half * 0.8, bend * 0.6 + tipBack * 0.4, -half * 0.35, bend, 0, bend);
        ctx.bezierCurveTo(half * 0.35, bend, half * 0.8, bend * 0.6 + tipBack * 0.4, half, -tipBack);
        ctx.stroke();
        clearGlow(ctx);
        // A lighter face along the back of the limbs.
        ctx.strokeStyle = css(shadeHex(body, 1.6));
        ctx.lineWidth = Math.max(1, limb * 0.3);
        ctx.beginPath();
        ctx.moveTo(-half * 0.92, -tipBack * 0.7);
        ctx.bezierCurveTo(-half * 0.75, bend * 0.55, -half * 0.35, bend * 0.92, 0, bend * 0.92);
        ctx.bezierCurveTo(half * 0.35, bend * 0.92, half * 0.75, bend * 0.55, half * 0.92, -tipBack * 0.7);
        ctx.stroke();
        // Grip wrap.
        ctx.fillStyle = css(shadeHex(body, 0.45));
        ctx.fillRect(-limb * 1.6, bend - limb * 0.9, limb * 3.2, limb * 1.8);
        // A nocked arrow, so the bow reads at a glance.
        ctx.strokeStyle = "rgba(200,180,140,0.85)";
        ctx.lineWidth = Math.max(1, limb * 0.28);
        ctx.beginPath();
        ctx.moveTo(0, bend - limb);
        ctx.lineTo(0, -tipBack - span * 0.06);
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
        ctx.save();
        ctx.globalAlpha = root.dimmed ? 0.45 : 1.0;
        ctx.translate(width / 2, height / 2);
        // Weapons lie on the diagonal, point up and to the right, as they hang
        // on an armoury wall.
        ctx.rotate(-Math.PI / 4);
        var span = Math.sqrt(width * width + height * height) * 0.78;
        if (root.kind === "spear")
            drawSpear(ctx, span);
        else if (root.kind === "bow")
            drawBow(ctx, span * 0.86);
        else
            drawSword(ctx, span * 0.94);
        ctx.restore();
    }
}
