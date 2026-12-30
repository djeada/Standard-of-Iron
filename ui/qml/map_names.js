.pragma library

// Sets names down on a map one after another, the most important first. A name
// takes the first free side of its mark, and the side where fewest points of the
// road run through it. One that finds no room stays away until the map is closer.

function meets(a, b) {
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
}

function holds(a, point) {
    return point.x > a.x && point.x < a.x + a.width && point.y > a.y && point.y < a.y + a.height;
}

function beside(name, side) {
    var reach = name.reach;
    switch (side) {
    case "left":
        return Qt.rect(name.x - reach.left - name.width, name.y - name.height / 2, name.width, name.height);
    case "right":
        return Qt.rect(name.x + reach.right, name.y - name.height / 2, name.width, name.height);
    case "upper right":
        return Qt.rect(name.x + reach.right + name.line, name.y - reach.up - name.height, name.width, name.height);
    case "upper left":
        return Qt.rect(name.x - reach.left - name.line - name.width, name.y - reach.up - name.height, name.width, name.height);
    case "above":
        return Qt.rect(name.x + reach.middle - name.width / 2, name.y - reach.up - name.height, name.width, name.height);
    case "above right":
        return Qt.rect(name.x - 8, name.y - reach.up - name.height, name.width, name.height);
    case "above left":
        return Qt.rect(name.x + 8 - name.width, name.y - reach.up - name.height, name.width, name.height);
    case "below left":
        return Qt.rect(name.x - 8 - name.width, name.y + reach.down, name.width, name.height);
    case "below right":
        return Qt.rect(name.x + 8, name.y + reach.down, name.width, name.height);
    default:
        return Qt.rect(name.x + reach.middle - name.width / 2, name.y + reach.down, name.width, name.height);
    }
}

// names: [{x, y, width, height, line, reach: {left, right, up, down, middle}, sides, must, dot}]
// A dot is the mark of a place that is left out when its name is.
// Returns one entry per name: {x, y, shown}.
function set_down(names, marks, road, room) {
    var taken = marks.slice();
    var placed = [];
    for (var i = 0; i < names.length; ++i) {
        var name = names[i];
        var best = null;
        var best_ink = null;
        var least = 1e9;
        var in_view = name.x >= room.x && name.y >= room.y && name.x <= room.x + room.width && name.y <= room.y + room.height;
        var free = function (mark) {
            return !meets(name.dot, mark);
        };
        if (name.dot && !taken.every(free))
            in_view = false;
        for (var s = 0; in_view && s < name.sides.length; ++s) {
            var spot = beside(name, name.sides[s]);
            // A name may slide along its side to stay in the picture.
            if (/above|below/.test(name.sides[s]))
                spot.x = Math.max(room.x, Math.min(room.x + room.width - spot.width, spot.x));
            if (spot.x < room.x || spot.y < room.y || spot.x + spot.width > room.x + room.width || spot.y + spot.height > room.y + room.height)
                continue;
            var cost = s * 0.9;
            // Letters fill the middle of their line, so lines may stand closer than their height.
            var ink = Qt.rect(spot.x, spot.y + name.line * 0.08, spot.width, spot.height - name.line * 0.16);
            for (var t = 0; t < taken.length && cost < 1000; ++t)
                if (meets(ink, taken[t]))
                    // A vital name can sit over a picture, never over another name.
                    cost += name.must && t < marks.length ? 100 : 1000;
            if (cost >= 1000)
                continue;
            for (var r = 0; r < road.length; ++r)
                if (holds(ink, road[r]))
                    cost += 1.5;
            if (cost < least) {
                least = cost;
                best = spot;
                best_ink = ink;
            }
        }
        if (best)
            taken.push(best_ink);
        if (best && name.dot)
            taken.push(name.dot);
        placed.push({
                "x": best ? Math.round(best.x) : 0,
                "y": best ? Math.round(best.y) : 0,
                "width": name.width,
                "height": name.height,
                "shown": best !== null
            });
    }
    return placed;
}
