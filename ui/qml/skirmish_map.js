.pragma library

// Build a standalone editor-format map. Positions stay in grid coordinates until
// the ordinary map loader converts them, including in the Skirmish preview.
const palettes = {
    meadow: {
        light: "river_mist", hour: 8, tree: "cypress_tree",
        surface: {
            tree_mix: {olive: 0.9, cypress: 1.15}, blade_height: [0.55, 1.3],
            ground_type: "soil_fertile", moisture_level: 0.9, plant_density: 0.95,
            grass_primary: [0.17, 0.37, 0.19], grass_secondary: [0.30, 0.49, 0.24],
            grass_dry: [0.59, 0.53, 0.31], soil_color: [0.20, 0.15, 0.10]
        }
    },
    pine: {
        light: "pine_overcast", hour: 11, tree: "pine_tree",
        surface: {
            tree_mix: {pine: 1.2, cypress: 0.35}, terrain_macro_noise_scale: 0.024,
            ground_type: "forest_mud", moisture_level: 0.92, plant_density: 1.15,
            forest_density: 2.2, grass_primary: [0.12, 0.28, 0.17],
            grass_secondary: [0.19, 0.39, 0.24], soil_color: [0.12, 0.10, 0.08]
        }
    },
    alpine: {
        light: "alpine_clear", hour: 9, tree: "pine_tree",
        surface: {
            tree_mix: {pine: 1.1, cypress: 0}, terrain_rock_detail_strength: 0.72,
            ground_type: "alpine_mix", snow_coverage: 0.80, rock_exposure: 0.73,
            rock_low: [0.36, 0.41, 0.49], rock_high: [0.71, 0.77, 0.88],
            snow_color: [0.93, 0.95, 0.99], plant_density: 0.27
        }
    },
    olive: {
        light: "iberian_high_sun", hour: 14, tree: "olive_tree",
        surface: {
            ground_type: "grass_dry", moisture_level: 0.18, plant_density: 0.44,
            tree_mix: {olive: 2.1, cypress: 1.4, palm: 0.1}, grass_primary: [0.32, 0.34, 0.16],
            grass_secondary: [0.42, 0.45, 0.22], grass_dry: [0.65, 0.52, 0.28],
            soil_color: [0.47, 0.32, 0.18]
        }
    },
    canyon: {
        light: "canyon_dry", hour: 16, tree: "palm_tree",
        surface: {
            tree_mix: {cypress: 0.4}, grass_dry: [0.72, 0.51, 0.27],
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
    const woodland = options.woodland === undefined ? "natural" : options.woodland;
    const time = options.startTime === undefined ? "natural" : options.startTime;
    if (!["sparse", "natural", "dense"].includes(woodland)
            || !["natural", "dawn", "midday", "sunset"].includes(time)
            || ![240, 324, 400].includes(size) || !Object.keys(palettes).includes(options.biome)
            || !["river", "lakes", "highlands", "twin", "pass"].includes(landscape)
            || !Number.isInteger(players) || players < 2 || players > 6
            || !Number.isInteger(neutral) || neutral < 0 || neutral > 6
            || !Number.isInteger(options.seed) || options.seed < 1 || options.seed > 999999999)
        return {};

    // A very crowded bank can leave no safe site for a gold vein. In that case
    // try another layout from the same seed, never a map missing a resource.
    for (let attempt = 0; attempt < 8; ++attempt) {
        const state = (options.seed + Math.imul(attempt, 2654435761)) >>> 0;
        const world = build(options, name, description, state, woodland, time);
        if (world)
            return world;
    }
    return {};
}

function build(options, name, description, state, woodland, time) {
    const size = options.size, players = options.players;
    const neutral = options.barracks - players, landscape = options.landscape;
    function random(low, high) {
        state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
        return low + (high - low) * state / 4294967296;
    }

    const palette = palettes[options.biome];
    const middle = (size - 1) / 2, center = [middle, middle];
    const map = {
        name: name, description: description, coord_system: "grid",
        grid: {width: size, height: size, tile_size: 1},
        // Keep the lobby minimap and clickable camp preview facing the same way.
        camera: {center: [middle, 0, middle], distance: size * 1.1, tilt_deg: 48,
                 yaw: 0, fov_y: 45, near: 1, far: size * 3},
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

    // Keep the terrain stream unchanged when trying different light.
    if (time !== "natural")
        map.environment.start_time = {dawn: 7, midday: 13, sunset: 17}[time];
    const density = {sparse: 0.55, natural: 1, dense: 1.65}[woodland];
    map.biome.forest_density = rounded((map.biome.forest_density || 1) * density);

    // Place the road network first. Reserve whole segments (not just the
    // vertices), camp yards and resource sites before adding any obstacles.
    const corridors = [], reserved = [], starts = [];
    function reserve(p, radius) {
        reserved.push({p: p, radius: radius});
    }
    function clearOfSites(p, radius) {
        if (Math.min(p[0], p[1], size - 1 - p[0], size - 1 - p[1]) < radius)
            return false;
        for (let i = 0; i < reserved.length; ++i) {
            const site = reserved[i], reach = radius + site.radius;
            const dx = p[0] - site.p[0], dz = p[1] - site.p[1];
            if (dx * dx + dz * dz < reach * reach)
                return false;
        }
        return true;
    }
    function clear(p, radius) {
        if (!clearOfSites(p, radius))
            return false;
        for (let i = 0; i < corridors.length; ++i) {
            const line = corridors[i], reach = radius + line.margin;
            // Only project onto segments whose padded bounds overlap this site.
            if (p[0] < line.minX - reach || p[0] > line.maxX + reach
                    || p[1] < line.minZ - reach || p[1] > line.maxZ + reach)
                continue;
            if (distanceToSegment(p, line.a, line.b) < reach)
                return false;
        }
        return true;
    }
    function path(list, points, width, margin) {
        const last = points.length - 1;
        list.push({start: points[0], end: points[last], waypoints: points.slice(1, last), width: width});
        for (let i = 1; i <= last; ++i) {
            const a = points[i - 1], b = points[i];
            corridors.push({a: a, b: b, margin: margin,
                            minX: Math.min(a[0], b[0]), maxX: Math.max(a[0], b[0]),
                            minZ: Math.min(a[1], b[1]), maxZ: Math.max(a[1], b[1])});
        }
    }
    function road(a, b, bend) {
        const points = [a];
        if (bend) {
            const dx = b[0] - a[0], dz = b[1] - a[1];
            const normal = Math.atan2(dz, dx) + Math.PI / 2;
            const steps = Math.max(2, Math.ceil(Math.hypot(dx, dz) / 12));
            for (let i = 1; i < steps; ++i) {
                const t = i / steps;
                points.push(offset([a[0] + t * dx, a[1] + t * dz], normal, bend * 4 * t * (1 - t)));
            }
        }
        points.push(b);
        path(map.roads, points, 3.6, 4);
    }
    function prop(type, p, scale, angle) {
        map.world_props.push({type: type, x: p[0], z: p[1], scale: scale,
                              rotation: rounded(angle === undefined ? random(0, turn) : angle)});
    }
    function camp(p, owner, hub) {
        const facing = Math.atan2(hub[1] - p[1], hub[0] - p[0]);
        const id = owner ? "p" + owner + "_barracks" : "structure_" + map.structures.length;
        map.structures.push({id: id, type: "barracks", x: p[0], z: p[1], player_id: owner,
                             team_id: owner, max_population: owner ? 140 : 50,
                             rotation: rounded(90 - facing * 180 / Math.PI)});
        reserve(p, owner ? 19 : 15);
        map.terrain.push({type: "flat", x: p[0], z: p[1], width: 35, depth: 35});
        prop("firecamp", offset(p, facing + Math.PI, 9), 1);
        if (owner) {
            starts.push({p: p, facing: facing});
            for (const sign of [-1, 1]) {
                const unit = offset(p, facing + sign * 0.55, 13);
                map.spawns.push({type: sign < 0 ? "builder" : "healer",
                                 player_id: owner, x: unit[0], z: unit[1]});
                // The runtime builds homes behind the gate, 7.5 m either side.
                prop("tent", offset(p, facing + sign * 2.72, 16), 0.9);
            }
        }
        return offset(p, facing, 7.5);
    }

    // Each crossing has a straight stretch of water and a level road
    // spanning both landings. Ease the channel into bends between bridges.
    function valley(twin) {
        const across = random(0, 1) < 0.5;
        function xy(x, z) {
            return across ? [rounded(z), rounded(x)] : [rounded(x), rounded(z)];
        }
        function channel(axis) {
            const swing = twin ? 0.016 : 0.033;
            const edge = twin ? size * 0.03 : 12;
            const river = [xy(axis + random(-edge, edge), 0)];
            function meander(x, z) {
                const last = river[river.length - 1];
                const x0 = last[across ? 1 : 0], z0 = last[across ? 0 : 1];
                const steps = Math.ceil((z - z0) / 7);
                for (let j = 1; j <= steps; ++j) {
                    const t = j / steps;
                    river.push(xy(x0 + (x - x0) * t * t * (3 - 2 * t), z0 + (z - z0) * t));
                }
            }
            const fractions = twin ? [0.293, 0.707] : [0.215, 0.50, 0.785];
            const crossings = [];
            for (const fraction of fractions) {
                const z = size * (fraction + random(-0.02, 0.02));
                const x = axis + size * random(-swing, swing);
                crossings.push({z: z, left: xy(x - 12, z), right: xy(x + 12, z)});
                meander(x, z - 10);
                river.push(xy(x, z + 10));
                map.bridges.push({start: xy(x - 6, z), end: xy(x + 6, z), width: 10, height: 0.6});
                if (crossings.length < fractions.length) {
                    const bend = twin ? 0.015 : 0.045;
                    meander(axis + size * random(-bend, bend), z + size * (twin ? 0.21 : 0.14));
                }
            }
            meander(axis + random(-edge, edge), size - 1);
            path(map.rivers, river, 8, 8);
            return crossings;
        }
        const west = channel(middle - (twin ? 0.19 * size : 0));
        const east = twin ? channel(middle + 0.19 * size) : west;
        const banks = [];
        for (const side of [-1, 1]) {
            const crossings = side < 0 ? west : east;
            const rows = twin ? [size * random(0.178, 0.214), middle, size * random(0.786, 0.822)]
                              : crossings.map(c => c.z);
            const hubs = rows.map(z => {
                const radius = twin ? random(0.271, 0.285) : random(0.218, 0.248);
                return xy(middle + side * size * radius, z + size * random(-0.027, 0.027));
            });
            banks.push(hubs);
            for (let i = 0; i < 2; ++i)
                road(hubs[i], hubs[i + 1], random(-5, 5));
            const count = side < 0 ? Math.ceil(players / 2) : Math.floor(players / 2);
            for (let i = 0; i < count; ++i) {
                const row = count === 1 ? 1 : (count === 2 ? i * 2 : i);
                const x = middle + side * size * (twin ? random(0.356, 0.38) : random(0.325, 0.35));
                const jitter = twin ? 0.018 : 0.045;
                const p = xy(x, rows[row] + random(-jitter, jitter) * size);
                const owner = 2 * i + (side < 0 ? 1 : 2);
                road(camp(p, owner, hubs[row]), hubs[row], random(-2, 2));
            }
        }

        function cross(from, span, to) {
            road(from, span.left, random(-4, 4));
            road(span.left, span.right, 0);
            road(span.right, to, random(-4, 4));
        }
        if (twin) {
            // A contested island with a north-south supply road. An army can
            // hold its near bridges or push inland for the neutral barracks.
            const spine = [0.30, 0.50, 0.70].map(z => xy(middle + size * random(-0.012, 0.012),
                                                    size * (z + random(-0.016, 0.016))));
            for (let i = 0; i < 2; ++i) {
                road(spine[i], spine[i + 1], random(-3, 3));
                cross(banks[0][i * 2], west[i], spine[i * 2]);
                cross(spine[i * 2], east[i], banks[1][i * 2]);
            }
            const sites = [1, 1, 0, 2, 2, 0];
            const flank = random(0, 1) > 0.5 ? 1 : -1;
            for (let i = 0; i < neutral; ++i) {
                const row = sites[i], side = i % 2 ? flank : -flank;
                const x = middle + side * size * random(0.077, 0.086);
                const p = xy(x, size * (0.13 + row * 0.37 + random(-0.02, 0.02)));
                road(camp(p, 0, spine[row]), spine[row], random(-2, 2));
            }
            return;
        }
        for (let i = 0; i < west.length; ++i)
            cross(banks[0][i], west[i], banks[1][i]);
        const sites = [0.355, 0.645, 0.645, 0.355, 0.10, 0.90];
        for (let i = 0; i < neutral; ++i) {
            const bank = i % 2, side = 2 * bank - 1;
            const x = middle + side * size * random(0.125, 0.145);
            const p = xy(x, size * (sites[i] + random(-0.012, 0.012)));
            const hub = banks[bank][i < 2 ? 1 : (sites[i] < 0.5 ? 0 : 2)];
            road(camp(p, 0, hub), hub, random(-3, 3));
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
            road(camp(p, home ? i + 1 : 0, hub), hub, random(-2, 2));
        }
    }

    // Two winding passes skirt the same massif. A fort at either saddle can
    // watch both approaches, with outposts tucked into the lower foothills.
    function pass() {
        const across = random(0, 1) < 0.5;
        const tilt = random(-0.16, 0.16);
        function point(x, z) {
            const u = rounded(middle + size * (x + tilt * z));
            const v = rounded(middle + size * z);
            return across ? [v, u] : [u, v];
        }
        const mouths = [[], []];
        const objectives = [];
        for (const end of [-1, 1]) {
            const saddle = point(0, end * random(0.216, 0.234));
            objectives.push([point(0, end * 0.312), saddle]);
            for (const side of [-1, 1]) {
                const shoulder = point(side * 0.15, end * random(0.241, 0.265));
                const mouth = point(side * 0.242, end * random(0.206, 0.225));
                mouths[side < 0 ? 0 : 1].push(mouth);
                road(mouth, shoulder, end * random(1, 4));
                road(shoulder, saddle, -end * random(1, 3));
                objectives.push([point(side * 0.15, end * 0.115), shoulder]);
            }
        }
        // Each side can reinforce either pass from its main junction.
        for (let bank = 0; bank < 2; ++bank) {
            const side = bank * 2 - 1;
            const fork = point(side * random(0.216, 0.235), random(-0.02, 0.02));
            const hubs = [mouths[bank][0], fork, mouths[bank][1]];
            for (const mouth of mouths[bank])
                road(fork, mouth, random(-4, 4));
            const count = Math.floor((players + 1 - bank) / 2);
            for (let i = 0; i < count; ++i) {
                const row = count === 1 ? 1 : (count === 2 ? i * 2 : i);
                const p = point(side * random(0.337, 0.355),
                                (row - 1) * 0.255 + random(-0.023, 0.023));
                road(camp(p, 2 * i + bank + 1, hubs[row]), hubs[row], random(-2, 2));
            }
        }
        // Claim the two saddles first, then diagonally opposite outposts.
        const order = [0, 3, 1, 5, 2, 4];
        for (let i = 0; i < neutral; ++i) {
            const site = objectives[order[i]];
            road(camp(site[0], 0, site[1]), site[1], random(-1, 1));
        }

        // Overlapping crests form one ridge. The terrain builder takes their
        // maximum height, so the shoulders fall away from the central summit.
        function peak(x, z, radius, height, angle) {
            const p = point(x, z);
            const r = radius * size;
            map.terrain.push({type: "mountain", x: p[0], z: p[1],
                              width: rounded(1.9 * r), depth: rounded(random(1.13, 1.48) * r),
                              height: rounded(height), rotation: rounded(across ? 90 - angle : angle)});
            reserve(p, r + 2);
        }
        const bearing = 90 - Math.atan(tilt) * 180 / Math.PI;
        peak(0, 0, 0.111, random(12, 15), bearing);
        for (const end of [-1, 1]) {
            peak(random(-0.016, 0.016), end * 0.106, 0.068, random(7, 11),
                 bearing + random(-16, 16));
            peak(0, end * 0.435, 0.056, random(9, 12), bearing);
            for (const side of [-1, 1])
                peak(side * 0.082, end * 0.416, 0.059, random(6, 9),
                     -side * end * random(12, 34));
        }
    }

    if (landscape === "river" || landscape === "twin")
        valley(landscape === "twin");
    else if (landscape === "pass")
        pass();
    else
        basin();

    function wood(p, radius) {
        map.forests.push({x: p[0], z: p[1], radius: radius});
        reserve(p, radius * 1.3);
    }

    // Try the same walking distance for every army before considering
    // adjacent rings on crowded maps. Keep the gold curse clear of roads.
    function resourceSite(start, reach, bearing, clearance) {
        for (const shift of [0, -2, 2, -4, 4]) {
            for (let i = 0; i < 72; ++i) {
                const p = offset(start.p, start.facing + bearing + i * turn / 72, reach + shift);
                if (clear(p, clearance))
                    return p;
            }
        }
        return null;
    }
    function provision(type, reach, bearing, clearance) {
        for (const start of starts) {
            const p = resourceSite(start, reach, bearing, clearance);
            if (!p)
                return false;
            if (type === "forest") {
                wood(p, 9);
                // A forest marks the terrain. The engine can skip individual
                // trees when scattering, so supply actual harvestable timber.
                for (let i = 0; i < 3; ++i) {
                    const angle = start.facing + turn * i / 3;
                    prop(palette.tree, offset(p, angle, 4), 0.9, angle);
                }
            } else {
                prop(type, p, 1);
                reserve(p, type === "cursed_gold_vein" ? 9 : 6);
            }
        }
        return true;
    }
    if (!provision("forest", 34, 1.65, 12) || !provision("iron_ore", 27, -1.65, 5)
            || !provision("cursed_gold_vein", 42, 0.72, 7) || !provision("boulder", 30, 2.7, 5))
        return null;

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
    scatter((options.biome === "pine" ? 20 : 10) * scale * density, 9, 20 * scale,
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
    // Trace the banks after laying out the routes. Leave gaps at bridges
    // and around camps and place small clumps of undergrowth by the water.
    function shoreline(p, inland) {
        if (!clear(p, 2.5))
            return;
        prop(palette.tree, p, rounded(random(0.65, 1.1)));
        for (const sign of [-1, 1])
            prop("plant", offset(p, inland + Math.PI + sign * 0.8, 1.9), 1.2);
        reserve(p, 3);
    }
    for (const river of map.rivers) {
        const points = [river.start, ...river.waypoints, river.end];
        for (let i = 1; i < points.length - 1; ++i) {
            if (random(0, 1) > 0.65)
                continue;
            const a = points[i - 1], b = points[i + 1];
            const normal = Math.atan2(b[1] - a[1], b[0] - a[0]) + (random(0, 1) < 0.5 ? -1 : 1) * Math.PI / 2;
            shoreline(offset(points[i], normal, random(11, 14)), normal);
        }
    }
    for (const lake of map.lakes) {
        for (const end of [0, Math.PI]) {
            const normal = lake.rotation * Math.PI / 180 + end + random(-0.4, 0.4);
            shoreline(offset([lake.x, lake.z], normal, lake.width * 0.55 + 3), normal);
        }
    }

    // Group ruins and homesteads along roads, with a cart or a statue on
    // the verge. The same clearance test protects the entire group.
    const countryside = options.biome === "meadow" || options.biome === "olive";
    let stops = 0;
    for (let i = 0; i < 60 && stops < 4 * scale; ++i) {
        const route = map.roads[Math.floor(random(0, map.roads.length))];
        if (!route.waypoints.length)
            continue;
        const index = Math.floor(random(0, route.waypoints.length));
        const a = index ? route.waypoints[index - 1] : route.start;
        const b = route.waypoints[index];
        const angle = Math.atan2(b[1] - a[1], b[0] - a[0]);
        const side = random(0, 1) < 0.5 ? -1 : 1;
        const p = offset(b, angle + side * Math.PI / 2, random(11, 15));
        if (!clear(p, 6.5))
            continue;
        const home = random(0, 1) < (countryside ? 0.8 : 0.25);
        prop(home ? "abandoned_home" : "ruins", p, 0.9, -angle);
        prop(home ? "supply_cart" : "statue", offset(p, angle, 4.6), 0.9, Math.PI / 2 - angle);
        prop(palette.tree, offset(p, angle, -4.7), 1.1);
        reserve(p, 7);
        ++stops;
    }
    scatter(9 * scale, 5, 8, (p, r) => {
        const angle = random(0, turn);
        prop("boulder", p, rounded(random(0.75, 1.25)));
        prop(random(0, 1) < 0.3 ? "dead_tree" : palette.tree, offset(p, angle, r * 0.65), 0.85);
        prop("plant", offset(p, angle + 1.5, r * 0.6), 1);
        reserve(p, r);
    });
    return map;
}
