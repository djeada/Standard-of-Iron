import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

Item {
    id: root

    anchors.fill: parent

    property var source: null
    property var projector: null
    property bool combatEnabled: true
    property bool economyEnabled: true
    property bool tacticsEnabled: true
    property var tacticalMarks: []
    property string tacticalNotice: ""

    readonly property bool reducedMotion: Design.A11y.reducedMotion
    readonly property real unit: Math.max(height / 1440, 0.68) * Design.A11y.uiScale
    readonly property int maxTicks: reducedMotion ? 12 : 18
    readonly property int maxTicksPerAnchor: 2
    readonly property int maxStruckPerAnchor: 4
    readonly property int activeTicks: tickLayer.children.length
    // Something stands over the field and has to follow the camera.
    readonly property bool tracking: visible && activeTicks + tacticalMarks.length > 0
    readonly property var resourceKeys: ["gold", "food", "wood", "stone", "iron"]
    property var activeByAnchor: new Map()

    Accessible.ignored: true

    function anchor_key(ev) {
        var anchor = Number(ev.anchor || 0);
        return anchor > 0 ? "t" + anchor : "";
    }

    function anchor_count(key) {
        return Number(root.activeByAnchor.get(key) || 0);
    }

    function anchor_busy(key, limit) {
        if (key.length === 0)
            return false;
        return root.anchor_count(key) >= limit;
    }

    function acquire_anchor(key) {
        if (key.length === 0)
            return;
        root.activeByAnchor.set(key, root.anchor_count(key) + 1);
    }

    function release_anchor(key) {
        if (key.length === 0)
            return;
        var left = root.anchor_count(key) - 1;
        if (left <= 0)
            root.activeByAnchor.delete(key);
        else
            root.activeByAnchor.set(key, left);
    }

    function resource_key(index) {
        return index >= 0 && index < root.resourceKeys.length ? root.resourceKeys[index] : "";
    }

    function resource_glyph(index) {
        var key = root.resource_key(index);
        return key.length > 0 ? Design.Icons.resourceGlyph(key) : "";
    }

    readonly property real playfieldTop: root.projector !== null ? root.projector.topInset : 0
    readonly property real playfieldBottom: root.height - (root.projector !== null ? root.projector.bottomInset : 0)

    function view_x(x, w) {
        return Math.max(4, Math.min(root.width - w - 4, x));
    }

    function view_y(y, h) {
        var low = root.playfieldTop + 4;
        var high = root.playfieldBottom - h - 4;
        if (high <= low)
            return y;
        return Math.max(low, Math.min(high, y));
    }

    function signed(amount) {
        return (amount > 0 ? "+" : amount < 0 ? "−" : "") + Math.abs(amount).toString();
    }

    function is_important(ev) {
        return !!ev.killingBlow || !!ev.focused || Number(ev.severity || 0.0) >= 0.25;
    }

    function shows_damage(ev) {
        if (Design.A11y.damageNumberMode === "off")
            return false;
        if (Design.A11y.damageNumberMode === "important")
            return root.is_important(ev);
        return true;
    }

    function accepts(ev) {
        if (ev.kind === "damage" || ev.kind === "heal")
            return root.combatEnabled && root.shows_damage(ev);
        return root.economyEnabled;
    }

    readonly property var resourceAccents: ({
            "gold": "#f5c400",
            "food": "#ff9a1f",
            "wood": "#b8742c",
            "stone": "#8d9bab",
            "iron": "#4f9be8"
        })

    function accent_for(ev) {
        if (ev.kind === "resource") {
            if (Number(ev.amount) < 0)
                return "#c2463c";
            return root.resourceAccents[root.resource_key(Number(ev.resource === undefined ? -1 : ev.resource))] || "#3fbf5f";
        }
        if (ev.kind === "reserve")
            return Number(ev.amount) < 0 ? "#7a5bd6" : "#9b7bff";
        if (ev.kind === "heal")
            return "#1fbf6a";
        if (ev.killingBlow)
            return ev.incoming ? "#b5122e" : "#ffb000";
        return ev.incoming ? "#e5322d" : "#f07f13";
    }

    function bare_ink_for(ev) {
        if (ev.kind === "heal")
            return "#9fe3b4";
        if (ev.incoming)
            return "#ff7a66";
        return ev.killingBlow ? "#ffcf70" : "#f6ead2";
    }

    function ink_for(accent) {
        return Qt.rgba(0.62 + accent.r * 0.38, 0.60 + accent.g * 0.40, 0.54 + accent.b * 0.46, 1.0);
    }

    function stack_offset_for(item) {
        var taken = 0;
        var siblings = tickLayer.children;
        for (var i = 0; i < siblings.length; ++i) {
            var other = siblings[i];
            if (other === item || !other.visible)
                continue;
            var reach = (other.width + item.width) / 2;
            if (Math.abs((other.x + other.width / 2) - (item.x + item.width / 2)) < reach && Math.abs(other.y - item.y) < item.height + 2)
                taken = Math.max(taken, other.stackOffset + other.height + 3);
        }
        return taken;
    }

    function label_for(ev) {
        if (ev.kind === "reserve")
            return qsTr("RESERVE");
        if (ev.kind !== "damage" || !ev.focused || ev.style === "struck")
            return "";
        if (ev.layoutImpact === "shielded")
            return qsTr("Shielded");
        if (ev.layoutImpact === "exposed")
            return qsTr("Exposed");
        return "";
    }

    function body_for(ev) {
        if (ev.kind === "resource" || ev.kind === "reserve")
            return root.signed(Number(ev.amount));
        var magnitude = Math.abs(Number(ev.amount));
        if (ev.kind === "heal")
            return "+" + magnitude.toString();
        return (ev.incoming ? "−" : "") + magnitude.toString();
    }

    Component {
        id: damageTick

        Item {
            id: tick

            required property int amount
            required property int hits
            required property real worldX
            required property real worldY
            required property real worldZ
            required property real severity
            required property int lane
            required property bool killingBlow
            required property bool incoming
            required property bool focused
            required property string kind
            required property string caption
            // Beside the blow in the commander's own fight: a bare number, close
            // to the body and soon gone.
            required property bool struck
            required property int resource
            required property int pairedResource
            required property int pairedAmount
            required property string anchorKey

            readonly property var event: ({
                    "kind": kind,
                    "amount": amount,
                    "killingBlow": killingBlow,
                    "incoming": incoming,
                    "severity": severity,
                    "resource": resource
                })

            readonly property var projection: {
                if (root.projector === null)
                    return null;
                root.projector.tick;
                return root.projector.project(worldX, worldY, worldZ);
            }

            property real progress: 0.0
            // One blow of a duel takes a twentieth of a champion's life, a heavy one a tenth.
            readonly property real weight: Math.max(0.0, Math.min(1.0, severity * (struck ? 8 : 1.4)))
            readonly property real rise: root.reducedMotion ? 6 : (struck ? 34 : 46 + weight * 28 + (killingBlow ? 16 : 0))
            readonly property real drift: root.reducedMotion ? 0 : lane * (struck ? 7 : 12)
            readonly property int life: root.reducedMotion ? 800 : (struck ? 900 : 1150) + (killingBlow ? 200 : 0)
            readonly property color accent: root.accent_for(tick.event)
            // In his own fight the player reads it out of the corner of his eye, and the men
            // grow with the window.
            readonly property real fontSize: struck ? Design.Typography.painted(42 + weight * 24 + (killingBlow ? 10 : 0), root.unit) : Design.Typography.display((focused ? 21 : 18) + (killingBlow ? 4 : 0) + weight * 4)
            readonly property bool loud: tick.incoming && tick.kind === "damage"
            readonly property color ink: tick.struck || tick.loud ? root.bare_ink_for(tick.event) : root.ink_for(tick.accent)
            property real stackOffset: 0
            // The blow drives it in at full size; a tally over a squad swells up instead.
            readonly property real pop: root.reducedMotion ? 1.0 : struck ? 1.0 + 0.45 * Math.max(0.0, 1.0 - progress / 0.22) : (progress < 0.08 ? 0.55 + progress * 8.0 : (progress < 0.2 ? 1.18 - (progress - 0.08) * 1.5 : 1.0))

            width: label.implicitWidth + 20
            height: label.implicitHeight + 6
            // A blow struck out of sight is not pinned to the edge of the view.
            readonly property bool inView: projection !== null && projection.x > -width && projection.x < root.width + width && projection.y > -height && projection.y < root.height + height
            visible: inView
            x: root.view_x((projection !== null ? projection.x : 0) - width / 2 + drift * progress, width)
            y: root.view_y((projection !== null ? root.projector.clamped_y(projection.y, height) : 0) - 22 - stackOffset - rise * progress, height)
            opacity: progress < 0.62 ? 1.0 : Math.max(0.0, 1.0 - ((progress - 0.62) / 0.38))
            scale: pop

            SequentialAnimation {
                running: true

                NumberAnimation {
                    target: tick
                    property: "progress"
                    from: 0.0
                    to: 1.0
                    duration: tick.life
                    easing.type: Easing.OutCubic
                }

                ScriptAction {
                    script: {
                        root.release_anchor(tick.anchorKey);
                        tick.destroy();
                    }
                }
            }

            Row {
                id: label

                anchors.centerIn: parent
                spacing: 3

                Text {
                    visible: tick.killingBlow && !tick.struck
                    anchors.verticalCenter: parent.verticalCenter
                    text: "☠"
                    font.family: Design.Typography.family
                    color: tick.ink
                    font.pixelSize: tick.fontSize
                    font.bold: true
                    style: Text.Outline
                    styleColor: "#cc000000"
                }

                Text {
                    visible: tick.resource >= 0
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.resource_glyph(tick.resource)
                    font.family: Design.Typography.family
                    color: tick.ink
                    font.pixelSize: tick.fontSize
                    font.bold: true
                    style: Text.Outline
                    styleColor: "#cc000000"
                }

                Text {
                    id: figure

                    anchors.verticalCenter: parent.verticalCenter
                    objectName: "floatingAmount"
                    text: root.body_for(tick.event)
                    color: tick.ink
                    font.family: Design.Typography.titleFamily
                    font.hintingPreference: Design.Typography.titleHinting
                    font.kerning: true
                    font.capitalization: Font.AllUppercase
                    font.pixelSize: tick.fontSize
                    font.bold: true
                    style: Text.Outline
                    styleColor: tick.struck ? Design.Theme.limewashEdge : "#cc000000"

                    // Lettering this large needs more than a hairline against sunlit sand.
                    Text {
                        visible: tick.struck
                        x: Math.round(tick.fontSize / 16)
                        y: x
                        z: -1
                        text: figure.text
                        color: Design.Theme.limewashEdge
                        font: figure.font
                    }
                }

                Text {
                    visible: tick.caption.length > 0
                    anchors.verticalCenter: parent.verticalCenter
                    text: tick.caption
                    font.family: Design.Typography.family
                    color: tick.ink
                    font.pixelSize: Math.max(Design.Typography.minimumSize, tick.fontSize - 6)
                    font.bold: true
                    style: Text.Outline
                    styleColor: "#cc000000"
                }

                Text {
                    visible: tick.pairedResource >= 0
                    anchors.verticalCenter: parent.verticalCenter
                    text: "→ " + root.resource_glyph(tick.pairedResource) + root.signed(tick.pairedAmount)
                    font.family: Design.Typography.family
                    color: tick.ink
                    font.pixelSize: Math.max(Design.Typography.minimumSize, tick.fontSize - 3)
                    font.bold: true
                    style: Text.Outline
                    styleColor: "#cc000000"
                }

                Text {
                    visible: tick.hits > 1 && tick.kind === "damage"
                    anchors.verticalCenter: parent.verticalCenter
                    text: "×" + tick.hits
                    font.family: Design.Typography.family
                    color: tick.ink
                    font.pixelSize: Math.max(Design.Typography.minimumSize, tick.fontSize - 6)
                    font.bold: true
                    style: Text.Outline
                    styleColor: "#cc000000"
                }
            }
        }
    }

    // Keep urgent formation labels independent of the damage-number setting.
    // Cull offscreen and overlapping labels before allocating any delegates.
    readonly property int markSpacing: Design.Typography.label * 10

    function sample_tactics() {
        if (!root.source || !root.projector || typeof root.source.tactical_frame !== "function")
            return;
        const frame = root.source.tactical_frame();
        if (frame.busy)
            return;
        const marks = frame.marks || [];
        const visibleMarks = [];
        const placed = [];
        const gap = root.markSpacing;
        for (let i = 0; i < marks.length && visibleMarks.length < 16; ++i) {
            const m = marks[i];
            const pt = root.projector.project(m.x, m.y, m.z);
            if (!pt || pt.x < 0 || pt.x > root.width || pt.y < root.playfieldTop || pt.y > root.playfieldBottom)
                continue;
            const busy = placed.some(function (other) {
                    return Math.abs(pt.x - other.x) < gap && Math.abs(pt.y - other.y) < gap * 0.22;
                });
            if (busy)
                continue;
            placed.push(pt);
            visibleMarks.push(m);
        }
        root.tacticalMarks = visibleMarks;
        root.tacticalNotice = frame.notice || "";
    }

    Timer {
        interval: 200
        running: root.tacticsEnabled && root.visible && root.source !== null && root.projector !== null
        repeat: true
        triggeredOnStart: true
        onTriggered: root.sample_tactics()
        onRunningChanged: {
            if (!running) {
                root.tacticalMarks = [];
                root.tacticalNotice = "";
            }
        }
    }

    Item {
        id: playfield

        objectName: "floatingNumbersPlayfield"
        x: 0
        y: root.playfieldTop
        width: root.width
        height: Math.max(0, root.playfieldBottom - root.playfieldTop)
        clip: true

        Item {
            id: tickLayer

            y: -playfield.y
            width: root.width
            height: root.height
        }

        Repeater {
            model: root.tacticalMarks.length

            delegate: Inscription {
                required property int index

                objectName: "formationTacticalMark"
                readonly property var mark: root.tacticalMarks[index] || ({})
                readonly property var point: {
                    if (!root.projector || !mark.label)
                        return null;
                    root.projector.tick;
                    return root.projector.project(mark.x, mark.y, mark.z);
                }

                visible: point !== null && point.x >= 0 && point.x <= root.width
                width: Math.max(implicitWidth, Math.min(fullWidth, root.markSpacing))
                x: point ? root.view_x(point.x - width / 2, width) : 0
                y: point ? point.y - playfield.y - height - 14 : 0
                text: mark.label ? (mark.routing ? "⇊  " : "") + mark.label : ""
                color: !mark.own ? Design.Theme.limewashGood : mark.routing ? Design.Theme.limewashBad : Design.Theme.ochre
            }
        }

        Lime {
            objectName: "tacticalAnnouncement"
            anchors.horizontalCenter: parent.horizontalCenter
            y: Design.Metrics.space8
            width: Math.min(parent.width - Design.Metrics.space16, implicitWidth)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            visible: text.length > 0
            text: root.tacticalNotice
            font.pixelSize: Design.Typography.subheading
        }
    }

    Timer {
        interval: 16
        running: root.source !== null && root.projector !== null && root.visible
        repeat: true
        onTriggered: {
            if (root.source === null)
                return;
            var events = root.source.pop_feedback_ticks();
            for (var i = 0; i < events.length; ++i) {
                var ev = events[i];
                if (!root.accepts(ev))
                    continue;
                var struck = ev.style === "struck";
                var key = root.anchor_key(ev);
                if (tickLayer.children.length >= root.maxTicks)
                    continue;
                if (!ev.killingBlow && root.anchor_busy(key, struck ? root.maxStruckPerAnchor : root.maxTicksPerAnchor))
                    continue;
                root.acquire_anchor(key);
                var spawned = damageTick.createObject(tickLayer, {
                        "amount": Number(ev.amount || 0),
                        "hits": Number(ev.hits || 1),
                        "worldX": Number(ev.x || 0.0),
                        "worldY": Number(ev.y || 0.0),
                        "worldZ": Number(ev.z || 0.0),
                        "severity": Number(ev.severity || 0.0),
                        "lane": Number(ev.lane || 0),
                        "killingBlow": !!ev.killingBlow,
                        "incoming": !!ev.incoming,
                        "focused": !!ev.focused,
                        "kind": String(ev.kind || "damage"),
                        "caption": root.label_for(ev),
                        "struck": struck,
                        "resource": Number(ev.resource === undefined ? -1 : ev.resource),
                        "pairedResource": Number(ev.pairedResource === undefined ? -1 : ev.pairedResource),
                        "pairedAmount": Number(ev.pairedAmount || 0),
                        "anchorKey": key
                    });
                if (spawned !== null)
                    spawned.stackOffset = root.stack_offset_for(spawned);
            }
        }
    }
}
