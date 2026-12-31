.pragma library

// Build a standalone editor-format map. Positions stay in grid coordinates until
// the ordinary map loader converts them, including in the Skirmish preview.
const palettes = {
    meadow: {
        light: "river_mist", hour: 8, tree: "cypress_tree",
        surface: {
            ground_type: "soil_fertile", moisture_level: 0.9, plant_density: 0.95,
            grass_primary: [0.17, 0.37, 0.19], grass_secondary: [0.30, 0.49, 0.24],
            grass_dry: [0.59, 0.53, 0.31], soil_color: [0.20, 0.15, 0.10]
        }
    },
    pine: {
        light: "pine_overcast", hour: 11, tree: "pine_tree",
        surface: {
            ground_type: "forest_mud", moisture_level: 0.92, plant_density: 1.15,
            forest_density: 2.2, grass_primary: [0.12, 0.28, 0.17],
            grass_secondary: [0.19, 0.39, 0.24], soil_color: [0.12, 0.10, 0.08]
        }
    },
    alpine: {
        light: "alpine_clear", hour: 9, tree: "pine_tree",
        surface: {
            ground_type: "alpine_mix", snow_coverage: 0.80, rock_exposure: 0.73,
            rock_low: [0.36, 0.41, 0.49], rock_high: [0.71, 0.77, 0.88],
            snow_color: [0.93, 0.95, 0.99], plant_density: 0.27
        }
    },
    olive: {
        light: "iberian_high_sun", hour: 14, tree: "olive_tree",
        surface: {
            ground_type: "grass_dry", moisture_level: 0.18, plant_density: 0.44,
            tree_mix: {olive: 2.1, cypress: 1.4}, grass_primary: [0.32, 0.34, 0.16],
            grass_secondary: [0.42, 0.45, 0.22], grass_dry: [0.65, 0.52, 0.28],
            soil_color: [0.47, 0.32, 0.18]
        }
    },
    canyon: {
        light: "canyon_dry", hour: 16, tree: "palm_tree",
        surface: {
            ground_type: "soil_rocky", rock_exposure: 0.9, crack_intensity: 0.55,
            moisture_level: 0.12, plant_density: 0.22, soil_color: [0.45, 0.27, 0.16],
            rock_low: [0.43, 0.24, 0.15], rock_high: [0.74, 0.46, 0.27]
        }
    }
};

const turn = 2 * Math.PI;

function rounded(x) {
    return Math.round(100 * x) / 100;
}

function offset(p, angle, distance) {
    return [rounded(p[0] + distance * Math.cos(angle)), rounded(p[1] + distance * Math.sin(angle))];
}

function distanceToSegment(p, a, b) {
    const dx = b[0] - a[0], dz = b[1] - a[1];
    const t = ((p[0] - a[0]) * dx + (p[1] - a[1]) * dz) / (dx * dx + dz * dz);
    const u = Math.max(0, Math.min(1, t));
    return Math.hypot(p[0] - a[0] - u * dx, p[1] - a[1] - u * dz);
}

function generate(options, name, description) {
    const size = options.size, players = options.players;
    const neutral = options.barracks - players, landscape = options.landscape;
    if (![240, 324, 400].includes(size) || !Object.keys(palettes).includes(options.biome)
            || !["river", "lakes", "highlands"].includes(landscape)
            || !Number.isInteger(players) || players < 2 || players > 6
            || !Number.isInteger(neutral) || neutral < 0 || neutral > 6
            || !Number.isInteger(options.seed) || options.seed < 1 || options.seed > 999999999)
        return {};

    // Use a private, reproducible stream. Generating a map must never advance
    // the simulation's random state or change the next seed shown by the UI.
    let state = options.seed;
    function random(low, high) {
        state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
        return low + (high - low) * state / 4294967296;
    }

    const palette = palettes[options.biome];
    const middle = (size - 1) / 2, center = [middle, middle];
    const map = {
        name: name, description: description, coord_system: "grid",
        grid: {width: size, height: size, tile_size: 1},
        camera: {center: [middle, 0, middle], distance: size * 1.1, tilt_deg: 48,
                 yaw: 225, fov_y: 45, near: 1, far: size * 3},
        max_troops_per_player: 900,
        biome: Object.assign({seed: options.seed, height_noise: [0.22, 0.06]}, palette.surface),
        environment: {lighting_profile: palette.light, start_time: rounded(palette.hour + random(-1, 1)),
                      time_mode: "continuous", day_length_seconds: 4800,
                      cloud_cover: rounded(random(0.08, options.biome === "pine" ? 0.7 : 0.3))},
        starting_resources: {gold: 500, food: 300, wood: 300, stone: 150, iron: 200},
        victory: {type: "elimination", key_structures: ["barracks"],
                  defeat_conditions: ["no_key_structures", "no_commander", "only_commander_remaining"]},
        structures: [], spawns: [], roads: [], rivers: [], bridges: [], lakes: [],
        terrain: [], forests: [], farmland: [], world_props: []
    };

    // Place the road network first. Reserve whole segments (not just the
    // vertices), camp yards and resource sites before adding any obstacles.
    const corridors = [], reserved = [], starts = [];
    function reserve(p, radius) {
        reserved.push({p: p, radius: radius});
    }
    function clearOfSites(p, radius) {
        if (Math.min(p[0], p[1], size - 1 - p[0], size - 1 - p[1]) < radius)
            return false;
        for (const site of reserved) {
            if (Math.hypot(p[0] - site.p[0], p[1] - site.p[1]) < radius + site.radius)
                return false;
        }
        return true;
    }
    function clear(p, radius) {
        if (!clearOfSites(p, radius))
            return false;
        for (const line of corridors) {
            if (distanceToSegment(p, line.a, line.b) < radius + line.margin)
                return false;
        }
        return true;
    }
    function path(list, points, width, margin) {
        const last = points.length - 1;
        list.push({start: points[0], end: points[last], waypoints: points.slice(1, last), width: width});
        for (let i = 1; i <= last; ++i)
            corridors.push({a: points[i - 1], b: points[i], margin: margin});
    }
    function road(a, b, bend) {
        const points = [a];
        if (bend) {
            const mid = [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2];
            const normal = Math.atan2(b[1] - a[1], b[0] - a[0]) + Math.PI / 2;
            points.push(offset(mid, normal, bend));
        }
        points.push(b);
        path(map.roads, points, 3.6, 4);
    }
    function prop(type, p, scale) {
        map.world_props.push({type: type, x: p[0], z: p[1], scale: scale,
                              rotation: rounded(random(0, turn))});
    }
    function camp(p, owner, facing) {
        const id = owner ? "p" + owner + "_barracks" : "structure_" + map.structures.length;
        map.structures.push({id: id, type: "barracks", x: p[0], z: p[1], player_id: owner,
                             team_id: owner, max_population: owner ? 140 : 50});
        reserve(p, owner ? 19 : 15);
        map.terrain.push({type: "flat", x: p[0], z: p[1], width: 35, depth: 35});
        prop("firecamp", offset(p, facing + Math.PI, 9), 1);
        if (owner) {
            starts.push({p: p, facing: facing});
            for (const sign of [-1, 1]) {
                const unit = offset(p, facing + sign * 0.55, 13);
                map.spawns.push({type: sign < 0 ? "builder" : "healer",
                                 player_id: owner, x: unit[0], z: unit[1]});
                prop("tent", offset(p, facing + sign * 2.3, 15), 0.9);
            }
        }
        return offset(p, facing, 7.5);
    }

    // Opposing banks share a winding channel. Each bridge sits on a straight
    // stretch, with a matching road all the way across both landings.
    function valley() {
        const across = random(0, 1) < 0.5;
        function xy(x, z) {
            return across ? [rounded(z), rounded(x)] : [rounded(x), rounded(z)];
        }
        const river = [xy(middle + random(-12, 12), 0)];
        const crossings = [0.215, 0.50, 0.785];
        const rows = [];
        for (const fraction of crossings) {
            const z = size * (fraction + random(-0.02, 0.02));
            const x = middle + size * random(-0.033, 0.033);
            rows.push(z);
            river.push(xy(x, z - 10), xy(x, z + 10));
            map.bridges.push({start: xy(x - 6, z), end: xy(x + 6, z), width: 10, height: 0.6});
            if (fraction < 0.785)
                river.push(xy(middle + size * random(-0.045, 0.045), z + size * 0.14));
        }
        river.push(xy(middle + random(-12, 12), size - 1));
        path(map.rivers, river, 8, 8);

        const banks = [];
        for (const side of [-1, 1]) {
            const facing = (across ? Math.PI / 2 : 0) + (side > 0 ? Math.PI : 0);
            const hubs = rows.map(z => xy(middle + side * size * random(0.21, 0.236), z));
            banks.push(hubs);
            for (let i = 0; i < 2; ++i)
                road(hubs[i], hubs[i + 1], random(-5, 5));
            const count = side < 0 ? Math.ceil(players / 2) : Math.floor(players / 2);
            for (let i = 0; i < count; ++i) {
                const row = count === 1 ? 1 : (count === 2 ? i * 2 : i);
                const x = middle + side * size * random(0.325, 0.35);
                const p = xy(x, rows[row] + random(-0.045, 0.045) * size);
                const owner = 2 * i + (side < 0 ? 1 : 2);
                road(camp(p, owner, facing), hubs[row], random(-2, 2));
            }
        }
        for (let i = 0; i < rows.length; ++i)
            road(banks[0][i], banks[1][i], 0);
        const sites = [0.355, 0.645, 0.645, 0.355, 0.10, 0.90];
        for (let i = 0; i < neutral; ++i) {
            const bank = i % 2, side = 2 * bank - 1;
            const x = middle + side * size * random(0.125, 0.145);
            const p = xy(x, size * (sites[i] + random(-0.012, 0.012)));
            const hub = banks[bank][i < 2 ? 1 : (sites[i] < 0.5 ? 0 : 2)];
            const gate = camp(p, 0, Math.atan2(hub[1] - p[1], hub[0] - p[0]));
            road(gate, hub, random(-3, 3));
        }
    }

    // In a basin, two flanking routes around the centre always remain open.
    // Offset the inner camps from the starts so that neighbours contest them.
    function basin() {
        const phase = random(0, turn);
        const ring = [];
        for (let i = 0; i < 12; ++i)
            ring.push(offset(center, phase + turn * i / 12, size * random(0.228, 0.26)));
        for (let i = 0; i < ring.length; ++i)
            road(ring[i], ring[(i + 1) % ring.length], random(-3, 3));
        for (let i = 0; i < players + neutral; ++i) {
            const home = i < players;
            const index = home ? i / players : (i - players + 0.5) / neutral;
            // Six camps on the smallest inner ring still need 34 cells
            // between centres, even when two roll towards one another.
            const jitter = home ? 0.09 : 0.03;
            const angle = phase + turn * index + random(-jitter, jitter);
            const radius = home ? random(0.353, 0.372) : (neutral === 1 ? 0 : 0.15);
            const p = offset(center, angle, radius * size);
            const hub = ring[Math.round(index * 12) % 12];
            const facing = Math.atan2(hub[1] - p[1], hub[0] - p[0]);
            road(camp(p, home ? i + 1 : 0, facing), hub, random(-2, 2));
        }
    }

    if (landscape === "river")
        valley();
    else
        basin();

    function wood(p, radius) {
        map.forests.push({x: p[0], z: p[1], radius: radius});
        reserve(p, radius * 1.3);
    }

    // Give each army timber and minerals at the same distances. Sweep around
    // each start for a clear patch instead of letting scenery decide access.
    for (const resource of ["forest", "iron_ore", "cursed_gold_vein"]) {
        for (const start of starts) {
            const forest = resource === "forest";
            const reach = forest ? 34 : (resource === "iron_ore" ? 27 : 42);
            const angle = start.facing + (forest ? 1.65 : resource === "iron_ore" ? -1.65 : 0.72);
            for (let i = 0; i < 48; ++i) {
                const p = offset(start.p, angle + i * turn / 48, reach);
                if (!clear(p, forest ? 12 : 5))
                    continue;
                if (forest) {
                    wood(p, 9);
                } else {
                    prop(resource, p, 1);
                    reserve(p, 6);
                }
                break;
            }
        }
    }

    function landform(p, radius, type) {
        const width = rounded(1.9 * radius), depth = rounded(random(1.05, 1.7) * radius);
        const shape = {type: type, x: p[0], z: p[1], width: width, depth: depth,
                       rotation: rounded(random(-75, 75))};
        shape.height = rounded(type === "hill" ? random(1.8, 3.2) : random(5, 11));
        if (type === "hill") {
            const angle = shape.rotation * Math.PI / 180;
            shape.shape = "blob";
            shape.entrances = [-1, 1].map(sign => {
                const ramp = offset(p, angle, sign * width * 0.44);
                return {x: ramp[0], z: ramp[1]};
            });
        }
        map.terrain.push(shape);
        reserve(p, radius + 1);
    }

    // Match the topology audit: each lake either shapes a road or meets the
    // boundary. Allow for the natural shoreline's ripples on the road side.
    function lakes() {
        for (let i = 0; i < 180 && map.lakes.length < size / 60; ++i) {
            const p = [rounded(random(10, size - 10)), rounded(random(10, size - 10))];
            const edge = Math.min(p[0], p[1], size - 1 - p[0], size - 1 - p[1]);
            let nearest = size;
            for (const line of corridors)
                nearest = Math.min(nearest, distanceToSegment(p, line.a, line.b));
            const radius = Math.min(edge - 0.25, nearest - 2.95);
            if (radius < 10 || radius > 24 || !clearOfSites(p, radius))
                continue;
            map.lakes.push({x: p[0], z: p[1], width: rounded(radius * 2),
                            depth: rounded(radius * random(1.3, 1.8)), rotation: rounded(random(0, 180))});
            reserve(p, radius * 1.1);
        }
    }

    // Prefer larger features in open country, then fill the intervening
    // pockets with small copses, farms and roadside ruins.
    if (landscape === "highlands" && neutral !== 1) {
        const r = neutral ? size * 0.073 : size * 0.15;
        if (clear(center, r))
            landform(center, r, "hill");
    }
    function scatter(count, low, high, place) {
        const attempts = Math.ceil(count) * 24;
        for (let i = 0; i < attempts && count > 0; ++i) {
            const p = [rounded(random(low, size - low)), rounded(random(low, size - low))];
            // Fit the remaining features into smaller gaps on crowded maps.
            const r = random(low, low + (high - low) * (1 - i / attempts));
            if (clear(p, r + 1)) {
                place(p, r);
                --count;
            }
        }
    }
    const scale = size / 240;
    if (landscape === "lakes")
        lakes();
    scatter((landscape === "highlands" ? 11 : 6) * scale, 11, 26 * scale,
            (p, r) => landform(p, r, random(0, 1) < 0.5 ? "mountain" : "hill"));
    scatter((options.biome === "pine" ? 20 : 10) * scale, 9, 20 * scale,
            (p, r) => wood(p, rounded(r / 1.3)));
    if (options.biome === "meadow" || options.biome === "olive") {
        scatter(12, 10, 16, (p, r) => {
            const angle = random(0, turn);
            map.farmland.push({x: p[0], z: p[1], width: rounded(1.3 * r), depth: rounded(r),
                               rotation: rounded(angle * 180 / Math.PI)});
            for (const side of [-1, 0, 1]) {
                const tree = offset(offset(p, angle, side * r * 0.5), angle + Math.PI / 2, r * 0.7);
                prop(palette.tree, tree, 1);
            }
            reserve(p, r + 1);
        });
    }
    scatter(14 * scale, 5, 8, (p, r) => {
        const angle = random(0, turn);
        prop(random(0, 1) < 0.5 ? "ruins" : "boulder", p, 0.85);
        prop(palette.tree, offset(p, angle, r * 0.72), 1.3);
        prop("plant", offset(p, angle + 1, r * 0.6), 1);
        reserve(p, r);
    });
    return map;
}
