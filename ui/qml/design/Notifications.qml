pragma Singleton
import QtQuick 2.15

QtObject {
    id: root

    readonly property var priorities: ["critical", "urgent", "info", "ambient"]

    property var queue: []
    readonly property int count: queue.length
    readonly property var current: queue.length > 0 ? queue[0] : null

    signal presented(var entry)
    signal dismissed(var entry)

    function rank(priority) {
        var index = root.priorities.indexOf(priority);
        return index < 0 ? root.priorities.length : index;
    }

    function push(priority, message, options) {
        var opts = options || {};
        var normalized = root.rank(priority) < root.priorities.length ? priority : "info";
        var channel = opts.channel || "";
        if (channel !== "") {
            var merged = root.queue.slice();
            for (var i = 0; i < merged.length; ++i) {
                if (merged[i].channel === channel) {
                    merged[i] = Object.assign({}, merged[i], {
                            "repeats": merged[i].repeats + 1,
                            "message": message,
                            "watchSecond": opts.watchSecond,
                            "activate": opts.activate || merged[i].activate,
                            "priority": root.rank(normalized) < root.rank(merged[i].priority) ? normalized : merged[i].priority
                        });
                    root.queue = root.sorted(merged);
                    return merged[i].id;
                }
            }
        }
        var entry = {
            "id": ++root.m_nextId,
            "priority": normalized,
            "message": message,
            "watchSecond": opts.watchSecond,
            "detail": opts.detail || "",
            "icon": opts.icon || "",
            "channel": channel,
            "sticky": opts.sticky === true,
            "activate": opts.activate || null,
            "repeats": 1,
            "sequence": ++root.m_sequence
        };
        root.queue = root.sorted(root.queue.concat([entry]));
        root.presented(entry);
        return entry.id;
    }

    function critical(message, options) {
        return root.push("critical", message, options);
    }

    function urgent(message, options) {
        return root.push("urgent", message, options);
    }

    function info(message, options) {
        return root.push("info", message, options);
    }

    function ambient(message, options) {
        return root.push("ambient", message, options);
    }

    // Buried rows have no running dwell timer. Age the entire Watch queue
    // in simulation seconds, including across load, retry and fast-forward.
    function expireWatch(now) {
        root.queue.slice().forEach(function (entry) {
                if (entry.sticky || !(entry.watchSecond >= 0))
                    return;
                const lifetime = entry.priority === "urgent" ? 12 : 8;
                if (now < entry.watchSecond || now - entry.watchSecond >= lifetime)
                    root.dismiss(entry.id);
            });
    }

    function dismiss(id) {
        var remaining = [];
        var removed = null;
        for (var i = 0; i < root.queue.length; ++i) {
            if (root.queue[i].id === id)
                removed = root.queue[i];
            else
                remaining.push(root.queue[i]);
        }
        if (removed === null)
            return false;
        root.queue = remaining;
        root.dismissed(removed);
        return true;
    }

    function activate(id) {
        for (var i = 0; i < root.queue.length; ++i) {
            if (root.queue[i].id === id && typeof root.queue[i].activate === "function") {
                root.queue[i].activate();
                break;
            }
        }
        return root.dismiss(id);
    }

    function dismissCurrent() {
        return root.current !== null && root.dismiss(root.current.id);
    }

    function clear() {
        root.queue = [];
    }

    function sorted(entries) {
        var copy = entries.slice();
        copy.sort(function (a, b) {
                var byPriority = root.rank(a.priority) - root.rank(b.priority);
                return byPriority !== 0 ? byPriority : a.sequence - b.sequence;
            });
        return copy;
    }

    property int m_nextId: 0
    property int m_sequence: 0
}
