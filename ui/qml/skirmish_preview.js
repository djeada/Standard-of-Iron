.pragma library

// A small field map drawn directly from the unsaved battlefield. The decorative
// marks below use their own stream, independent of world generation.
const inks = {
    soil_fertile: ["#d0cb89", "#8ba966", "#426b43", "#72854c"],
    forest_mud: ["#acb47a", "#789060", "#254f40", "#48724d"],
    alpine_mix: ["#ebe9d8", "#a4b9b5", "#3a5b59", "#65807a"],
    grass_dry: ["#e6cc87", "#baac5c", "#536837", "#808741"],
    soil_rocky: ["#e8bd80", "#c47e50", "#60683e", "#8b853f"]
};

function paint(ctx, map, side) {
    ctx.reset();
    if (!map || !map.grid || side < 1)
        return;
    let state = map.biome.seed;
    function noise() {
        state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
        return state / 4294967296;
    }
    const size = map.grid.width, unit = side / size;
    const colors = inks[map.biome.ground_type];
    const turn = 2 * Math.PI;
    function dot(x, y, radius, color) {
        ctx.fillStyle = color;
        ctx.beginPath();
        ctx.arc(x, y, radius, 0, turn);
        ctx.fill();
    }
    function stroke(width, color) {
        ctx.strokeStyle = color;
        ctx.lineWidth = width;
        ctx.stroke();
    }
    function path(line) {
        ctx.beginPath();
        ctx.moveTo(line.start[0], line.start[1]);
        for (const point of line.waypoints || [])
            ctx.lineTo(point[0], point[1]);
        ctx.lineTo(line.end[0], line.end[1]);
    }
    function local(feature) {
        ctx.save();
        ctx.translate(feature.x, feature.z);
        ctx.rotate(feature.rotation * Math.PI / 180);
    }
    function contour(feature, scale) {
        ctx.beginPath();
        for (let i = 0; i < 32; ++i) {
            const t = turn * i / 32;
            const r = scale * (1 + 0.06 * Math.sin(3 * t + feature.x) + 0.04 * Math.cos(7 * t));
            const x = feature.width * 0.5 * r * Math.cos(t);
            const y = feature.depth * 0.5 * r * Math.sin(t);
            if (i === 0)
                ctx.moveTo(x, y);
            else
                ctx.lineTo(x, y);
        }
        ctx.closePath();
    }

    ctx.scale(unit, unit);
    ctx.lineJoin = "round";
    ctx.lineCap = "round";
    const ground = ctx.createLinearGradient(0, 0, size, size);
    ground.addColorStop(0, colors[0]);
    ground.addColorStop(1, colors[1]);
    ctx.fillStyle = ground;
    ctx.fillRect(0, 0, size, size);
    ctx.globalAlpha = 0.085;
    for (let i = 0; i < 280; ++i)
        dot(noise() * size, noise() * size, noise() * size * 0.075, colors[i % 2]);
    ctx.globalAlpha = 1;

    for (const field of map.farmland) {
        local(field);
        ctx.translate(-field.width / 2, -field.depth / 2);
        ctx.fillStyle = "#d5a755";
        ctx.fillRect(0, 0, field.width, field.depth);
        ctx.fillStyle = "#ab873f";
        for (let x = 1; x < field.width; x += 2.5)
            ctx.fillRect(x, 0, 0.75, field.depth);
        ctx.restore();
    }

    for (const hill of map.terrain) {
        if (hill.type === "flat")
            continue;
        local(hill);
        const peak = hill.type === "mountain";
        const shade = ctx.createLinearGradient(0, -hill.depth / 2, 0, hill.depth / 2);
        shade.addColorStop(0, peak ? "#fff6da" : colors[0]);
        shade.addColorStop(1, peak ? "#675747" : "#87774f");
        ctx.fillStyle = shade;
        contour(hill, 1);
        ctx.fill();
        for (const level of [1, 0.73, 0.47, 0.24]) {
            contour(hill, level);
            stroke(0.7, "rgba(77,51,28,0.42)");
        }
        ctx.restore();
    }

    for (const grove of map.forests) {
        const r = grove.radius;
        dot(grove.x, grove.z, r, colors[3]);
        const trees = 8 + Math.floor(r * 1.6 * Math.min(1.7, map.biome.forest_density));
        for (let i = 0; i < trees; ++i) {
            const angle = noise() * turn, d = Math.sqrt(noise()) * r;
            const x = grove.x + d * Math.cos(angle), y = grove.z + d * Math.sin(angle);
            const crown = 1.2 + noise() * 1.7;
            dot(x, y, crown, colors[2]);
            dot(x - 0.5, y - 0.7, crown * 0.7, colors[3]);
        }
    }

    for (const lake of map.lakes) {
        local(lake);
        contour(lake, 1);
        stroke(3.2, "#f5dfa4");
        ctx.fillStyle = "#4e969c";
        ctx.fill();
        contour(lake, 0.8);
        ctx.fillStyle = "#387888";
        ctx.fill();
        ctx.restore();
    }
    for (const river of map.rivers) {
        path(river);
        stroke(river.width + 3, "#e5d6a0");
        stroke(river.width, "#579ea2");
        stroke(river.width - 3, "#377b89");
    }
    for (const road of map.roads) {
        path(road);
        stroke(road.width + 0.6, "#997541");
        stroke(road.width - 1, "#fae5ab");
    }
    for (const bridge of map.bridges) {
        path(bridge);
        ctx.lineCap = "butt";
        stroke(bridge.width, "#543922");
        stroke(bridge.width * 0.63, "#c98c52");
    }

    // Tint only the ground. Keep the tactical marks legible at every hour.
    const hour = map.environment.start_time;
    if (hour < 9 || hour >= 16) {
        const sun = ctx.createLinearGradient(0, 0, size, 0);
        sun.addColorStop(0, hour < 9 ? "rgba(255,230,167,0.32)" : "rgba(98,49,60,0.20)");
        sun.addColorStop(1, hour < 9 ? "rgba(117,143,169,0.12)" : "rgba(255,147,61,0.38)");
        ctx.fillStyle = sun;
        ctx.fillRect(0, 0, size, size);
    }
    const mark = Math.min(9, 8 / unit);
    for (const site of map.world_props) {
        if (site.type !== "cursed_gold_vein")
            continue;
        ctx.save();
        ctx.translate(site.x, site.z);
        ctx.rotate(Math.PI / 4);
        ctx.fillStyle = "#5d3b18";
        ctx.fillRect(-mark * 0.7, -mark * 0.7, mark * 1.4, mark * 1.4);
        ctx.fillStyle = "#ffda50";
        ctx.fillRect(-mark * 0.48, -mark * 0.48, mark * 0.96, mark * 0.96);
        ctx.restore();
    }
    for (const camp of map.structures) {
        const x = camp.x, z = camp.z;
        if (camp.player_id > 0) {
            dot(x, z, mark * 1.22, "#422b1f");
            dot(x, z, mark, "#fff4d6");
            dot(x, z, mark * 0.77, "#a43121");
        } else {
            ctx.fillStyle = "#493727";
            ctx.fillRect(x - mark, z - mark, mark * 2, mark * 2);
            ctx.fillStyle = "#fff4d6";
            ctx.fillRect(x - mark * 0.65, z - mark * 0.65, mark * 1.3, mark * 1.3);
        }
    }
}
