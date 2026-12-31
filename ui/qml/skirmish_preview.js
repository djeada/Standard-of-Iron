.pragma library

// Paint the unsaved map with an independent, deterministic stream for decoration.
const inks = {
    soil_fertile: ["#d6ce86", "#85ac68", "#295333", "#78a751"],
    forest_mud: ["#bac47c", "#68875b", "#123e35", "#477b4c"],
    alpine_mix: ["#f2eee0", "#99baba", "#25494a", "#5a8880"],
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
        ctx.rotate((feature.rotation || 0) * Math.PI / 180);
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

    const alpine = map.biome.ground_type === "alpine_mix";
    const conifers = alpine || map.biome.ground_type === "forest_mud";
    for (const hill of map.terrain) {
        if (hill.type === "flat")
            continue;
        local(hill);
        const peak = hill.type === "mountain";
        const w = hill.width / 2, h = hill.depth / 2;
        const light = Math.cos(((hill.rotation || 0) + 45) * Math.PI / 180) > 0 ? 1 : -1;
        const shade = ctx.createLinearGradient(0, -h * light, 0, h * light);
        shade.addColorStop(0, peak ? "#fff6da" : colors[0]);
        shade.addColorStop(1, alpine ? "#566975" : peak ? "#59402e" : "#87774f");
        ctx.save();
        ctx.translate(1, light * 1.7);
        contour(hill, 1.06);
        ctx.fillStyle = "rgba(60,40,28,0.17)";
        ctx.fill();
        ctx.restore();
        ctx.fillStyle = shade;
        contour(hill, 1);
        ctx.fill();
        stroke(0.9, "rgba(70,49,26,0.5)");
        if (peak) {
            // Trace the crest and cut spurs down both faces.
            ctx.scale(1, light);
            let x = -w * 0.9, y = 0;
            for (let i = 1; i <= 8; ++i) {
                const u = (i - 4) / 4;
                const xx = u * w * 0.9, yy = (noise() - 0.55) * h * (1 - u * u) * 0.6;
                for (const sign of [-1, 1]) {
                    ctx.beginPath();
                    ctx.moveTo(x, y);
                    ctx.lineTo(xx, yy);
                    ctx.lineTo(xx - w * noise() * 0.24, sign * h * (0.9 - u * u * 0.6));
                    ctx.fillStyle = sign > 0 ? "rgba(54,39,39,0.37)" : "rgba(255,255,230,0.5)";
                    ctx.fill();
                }
                ctx.beginPath();
                ctx.moveTo(x, y);
                ctx.lineTo(xx, yy);
                stroke(alpine ? 2 : 1, "#fffce8");
                x = xx;
                y = yy;
            }
        } else {
            for (const level of [0.72, 0.44]) {
                ctx.translate(0, -light * h * 0.1);
                contour(hill, level);
                stroke(0.8, "rgba(77,51,28,0.46)");
            }
        }
        ctx.restore();
    }

    // Break the tree line into lobes and leave small gaps between crowns.
    for (const grove of map.forests) {
        const r = grove.radius;
        const trees = 6 + Math.ceil(r * r * 0.19 * Math.min(1.7, map.biome.forest_density));
        const phase = turn * noise();
        for (let k = 0; k < 3; ++k) {
            const a = (turn * k + Math.PI / 2 - phase) / 3;
            dot(grove.x + r * 0.5 * Math.cos(a), grove.z + r * 0.5 * Math.sin(a) + 1,
                r * 0.56, "rgba(52,55,26,0.25)");
        }
        for (let i = 0; i < trees; ++i) {
            const a = i * 2.4 + (noise() - 0.5) * 0.35;
            const d = Math.sqrt(i / trees) * r * (0.81 + 0.2 * Math.sin(3 * a + phase) + 0.13 * Math.cos(5 * a));
            const x = grove.x + d * Math.cos(a), y = grove.z + d * Math.sin(a);
            const c = 1.4 + noise() * 1.65;
            if (conifers) {
                ctx.beginPath();
                ctx.moveTo(x - c, y + c);
                ctx.lineTo(x, y - 2 * c);
                ctx.lineTo(x + c, y + c);
                ctx.fillStyle = colors[2];
                ctx.fill();
                ctx.beginPath();
                ctx.moveTo(x - c * 0.6, y + c * 0.4);
                ctx.lineTo(x, y - c * 1.6);
                stroke(c * 0.5, colors[3]);
            } else {
                dot(x + 0.6, y + 0.8, c, colors[2]);
                dot(x, y, c * 0.82, colors[3]);
                dot(x - c * 0.3, y - c * 0.3, c * 0.33, "rgba(232,237,147,0.45)");
            }
        }
    }

    // The small roofs and broken walls follow the actual roadside groups.
    for (const site of map.world_props) {
        const x = site.x, y = site.z;
        if (site.type.endsWith("_tree") && site.type !== "dead_tree") {
            dot(x + 0.6, y + 0.9, 2.2 * site.scale, colors[2]);
            dot(x, y, 1.8 * site.scale, colors[3]);
        } else if (site.type === "abandoned_home" || site.type === "ruins") {
            ctx.save();
            ctx.translate(x, y);
            ctx.rotate(-site.rotation);
            ctx.fillStyle = "rgba(54,34,21,0.42)";
            ctx.fillRect(-3, -1.5, 7, 5);
            if (site.type === "abandoned_home") {
                ctx.fillStyle = "#91482e";
                ctx.fillRect(-3, -2.5, 6, 5);
                ctx.fillStyle = "#f4b770";
                ctx.fillRect(-3, -2.5, 6, 2);
            } else {
                ctx.fillStyle = "#ede0bb";
                ctx.fillRect(-3, -2, 6, 1.6);
                ctx.fillRect(-3, -2, 1.6, 4);
                ctx.fillRect(1.4, 0.4, 1.6, 1.6);
            }
            ctx.restore();
        }
    }

    function glint(x, y) {
        ctx.fillStyle = "rgba(245,255,248,0.62)";
        ctx.fillRect(x - 1.6, y, 3.2, 0.7);
        ctx.fillRect(x - 0.4, y + 1.4, 1.8, 0.6);
    }
    for (const lake of map.lakes) {
        local(lake);
        contour(lake, 1);
        stroke(3.6, "#f5dfa4");
        ctx.fillStyle = "#54b8b2";
        ctx.fill();
        contour(lake, 0.81);
        ctx.fillStyle = "#247b90";
        ctx.fill();
        contour(lake, 0.58);
        ctx.fillStyle = "#265b75";
        ctx.fill();
        ctx.restore();
        glint(lake.x - 2, lake.z + 1);
        glint(lake.x + 1, lake.z - 2);
    }
    for (const river of map.rivers) {
        path(river);
        stroke(river.width + 4, "#ecd994");
        stroke(river.width + 1, "#54b8b2");
        stroke(Math.max(1, river.width - 2), "#247b90");
        stroke(river.width * 0.37, "#265b75");
        for (const p of river.waypoints || []) {
            if (noise() < 0.36)
                glint(p[0] + noise() * 2 - 1, p[1] - noise() * 1.8);
        }
    }
    for (const road of map.roads) {
        path(road);
        stroke(road.width + 0.7, "#855731");
    }
    for (const road of map.roads) {
        path(road);
        stroke(road.width - 1, "#fae5ab");
    }
    for (const bridge of map.bridges) {
        path(bridge);
        ctx.lineCap = "butt";
        stroke(bridge.width, "#543922");
        stroke(bridge.width * 0.63, "#c98c52");
        const dx = bridge.end[0] - bridge.start[0], dy = bridge.end[1] - bridge.start[1];
        ctx.save();
        ctx.translate(bridge.start[0], bridge.start[1]);
        ctx.rotate(Math.atan2(dy, dx));
        ctx.fillStyle = "#905335";
        const span = Math.hypot(dx, dy);
        for (let x = 1; x < span; x += 2.5)
            ctx.fillRect(x, -bridge.width / 3, 0.8, bridge.width * 0.66);
        ctx.restore();
    }

    // Tint only the ground. Keep the tactical marks legible at every hour.
    const hour = map.environment.start_time;
    if (hour < 9 || hour >= 16) {
        const sun = ctx.createLinearGradient(0, 0, size, 0);
        sun.addColorStop(0, hour < 9 ? "rgba(255,230,167,0.23)" : "rgba(98,49,60,0.16)");
        sun.addColorStop(1, hour < 9 ? "rgba(117,143,169,0.12)" : "rgba(255,147,61,0.29)");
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
        // Starting camps are interactive controls over the canvas.
        if (camp.player_id === 0) {
            ctx.fillStyle = "#493727";
            ctx.fillRect(x - mark, z - mark, mark * 2, mark * 2);
            ctx.fillStyle = "#fff4d6";
            ctx.fillRect(x - mark * 0.65, z - mark * 0.65, mark * 1.3, mark * 1.3);
        }
    }
}
