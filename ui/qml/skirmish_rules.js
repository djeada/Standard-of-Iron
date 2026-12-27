.pragma library

function map_entry(catalog, index) {
    if (!catalog || index < 0)
        return null;
    const count = catalog.length === undefined ? catalog.count : catalog.length;
    if (index >= count)
        return null;
    return (catalog.get ? catalog.get(index) : catalog[index]) || null;
}

function field(obj, key) {
    return obj && obj[key] !== undefined ? String(obj[key]) : "";
}

function value_for(obj, key) {
    if (!obj)
        return undefined;
    if (obj[key] !== undefined)
        return obj[key];
    if (obj.get !== undefined) {
        try {
            return obj.get(key);
        } catch (e) {
        }
    }
    return undefined;
}

function variant_list_to_array(value) {
    if (!value)
        return [];
    if (Array.isArray(value))
        return value;
    let result = [];
    if (typeof value.length === "number") {
        for (let i = 0; i < value.length; i++)
            result.push(value[i]);
        return result;
    }
    if (typeof value.count === "number") {
        for (let j = 0; j < value.count; j++) {
            if (value.get !== undefined)
                result.push(value.get(j));
            else
                result.push(value[j]);
        }
        return result;
    }
    return [];
}

function player_ids_for_map(mapData) {
    const supplied = variant_list_to_array(value_for(mapData, "player_ids"));
    if (supplied.length > 0)
        return supplied.map(id => Number(id));
    const ids = [];
    let count = Number(value_for(mapData, "playerCount") || 0);
    for (let i = 1; i <= count; i++)
        ids.push(i);
    return ids;
}

function map_is_solo_playable(mapData) {
    let solo = value_for(mapData, "soloPlayable");
    return solo === true || String(solo) === "true";
}

// Reserve valid old slots before filling gaps, so a displaced player never
// dislodges somebody whose slot still exists on the new battlefield.
function assign_slots(authored, previous) {
    const free = new Set(authored);
    const assigned = previous.map(id => free.delete(id) ? id : null);
    const remaining = authored.filter(id => free.has(id));
    let next = 0;
    return assigned.map(id => id === null ? remaining[next++] : id);
}

function team_count(seats) {
    return Math.max(2, Math.min(8, seats));
}

function distance_squared(a, b) {
    const dx = Number(a.previewX === undefined ? 0.5 : a.previewX) - Number(b.previewX === undefined ? 0.5 : b.previewX);
    const dy = Number(a.previewY === undefined ? 0.5 : a.previewY) - Number(b.previewY === undefined ? 0.5 : b.previewY);
    return dx * dx + dy * dy;
}

// Keep allied camps together and maximize distance to the nearest enemy.
// Breaking ties in authored order keeps default placements deterministic.
function choose_base(candidates, playerId, enemies, allies) {
    if (!candidates.length)
        return "";
    let best = null;
    let bestScore = -Infinity;
    if (enemies.length) {
        for (const candidate of candidates) {
            const nearest = Math.min(...enemies.map(enemy => distance_squared(candidate, enemy)));
            const penalty = allies.reduce((sum, ally) => sum + distance_squared(candidate, ally) * 0.25, 0);
            const score = nearest - penalty;
            if (score > bestScore) {
                best = candidate;
                bestScore = score;
            }
        }
    }
    const home = candidates.find(base => Number(base.defaultPlayerId) === Number(playerId));
    return String((best || home || candidates[0]).key);
}
