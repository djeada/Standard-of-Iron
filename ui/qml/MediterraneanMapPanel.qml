import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0
import StandardOfIron.Views 1.0
import "map_names.js" as MapNames

// The campaign map: Hannibal's road over a painted Mediterranean. Land he has
// not reached is bare plaster, and every battle he has fought is painted on it,
// as Gracchus had his Sardinian battles painted on the map he hung in Rome.
Item {
    id: root

    property var selected_mission: null
    property var missions: []
    property int reached_mission: 0
    property var campaign_state: null

    readonly property int selected_order: selected_mission && selected_mission.order_index !== undefined ? selected_mission.order_index : -1
    // Room at the foot of the map that something else stands in front of.
    property real foot: 0
    property real name_size: Design.Typography.label
    property real title_size: unit_px < 800 ? Design.Typography.bodyLarge : Design.Typography.heading

    readonly property color plaster: "#cebea2"
    readonly property color ink: "#2e1c1b"
    readonly property color sketch: "#7d2c1e"
    readonly property color road: "#641b52"

    // At rest the map frames the war: Spain to Apulia, the Alps to Zama. It never
    // shows less land than the panel holds, so no bare wall appears around it.
    readonly property real least_px: Math.max(viewport.width, viewport.height / 0.8014)
    readonly property real war_px: Math.max(least_px, Math.min(viewport.width / 0.70, viewport.height / 0.561))
    readonly property real fit_distance: viewport.height / Math.max(1, war_px * 0.8284)
    readonly property real furthest_zoom: war_px / Math.max(1, least_px)
    property real zoom: 1
    property real pan_u: 0
    property real pan_v: 0
    readonly property real distance: fit_distance * zoom
    readonly property real half_width: 0.4142 * distance * viewport.width / Math.max(1, viewport.height)
    readonly property real half_height: 0.4142 * distance
    readonly property real unit_px: viewport.height / (2 * half_height)
    readonly property real mark_scale: Math.max(0.62, Math.min(2.4, unit_px / 1100))
    // Close to the ground the wall painting becomes a landscape.
    readonly property real pitch: 90 - 34 * Math.max(0, Math.min(1, (0.85 - zoom) / 0.5))

    property string hover_province_id: ""
    property string hover_province_name: ""
    property string hover_province_owner: ""
    property point hover_point: Qt.point(0, 0)
    property int hover_battle: -1

    property var battles: []
    property var towns: []
    property int refresh: 0

    property alias key_handler: map_keys
    property var held_keys: ({})

    // A battle's picture stands on its place like a man on the ground: its foot at
    // the dot, leaning left (-1) or right (1) and raised by a share of its height. Its name
    // is set down by map_names.js, on the side named here before any other; "ahead"
    // is that side while the battle is still to come.
    readonly property var picture_places: ({
            "crossing_the_rhone": {
                "past": [-0.7, 0],
                "large": [-0.8, 0, "above"]
            },
            "crossing_the_alps": {
                "past": [-0.5, 0.05],
                "large": [-0.8, 0]
            },
            "battle_of_ticino": {
                "past": [-0.35, 0.35],
                "large": [0.8, 0.12],
                "ahead": "above right"
            },
            "battle_of_trebia": {
                "past": [0.8, 0, "right"],
                "large": [0.8, 0]
            },
            "battle_of_trasimene": {
                "past": [-0.2, 0],
                "large": [-0.6, 0, "corner"]
            },
            "battle_of_cannae": {
                "past": [0.2, 0],
                "large": [-0.2, 0.1]
            },
            "campania_campaign": {
                "past": [0.2, -0.05],
                "large": [0.6, 0]
            },
            "battle_of_zama": {
                "past": [-0.8, 0],
                "large": [-0.8, 0],
                "ahead": "left"
            }
        })
    readonly property var battle_words: ({
            "crossing_the_rhone": [qsTr("The Rhône"), qsTr("September 218 BC")],
            "crossing_the_alps": [qsTr("The Alps"), qsTr("October 218 BC")],
            "battle_of_ticino": [qsTr("Ticinus"), qsTr("November 218 BC")],
            "battle_of_trebia": [qsTr("Trebia"), qsTr("December 218 BC")],
            "battle_of_trasimene": [qsTr("Lake Trasimene"), qsTr("June 217 BC")],
            "battle_of_cannae": [qsTr("Cannae"), qsTr("August 216 BC")],
            "campania_campaign": [qsTr("Capua"), qsTr("216 BC")],
            "battle_of_zama": [qsTr("Zama"), qsTr("202 BC")]
        })
    // How large the map must be, in pixels per map width, before a town is shown.
    readonly property var town_scale: ({
            "Rome": 0,
            "Carthage": 0,
            "New Carthage": 0,
            "Saguntum": 0,
            "Massalia": 850,
            "Syracuse": 1600,
            "Tarentum": 1800,
            "Cirta": 1600,
            "Ariminum": 2000,
            "Placentia": 2600,
            "Mediolanum": 2600
        })
    readonly property var owner_colors: ({
            "rome": [0.71, 0.32, 0.235, 0.62],
            "carthage": [0.48, 0.165, 0.415, 0.50],
            "neutral": [0.937, 0.89, 0.796, 0.0]
        })

    component MapName: Text {
        color: root.ink
        font.family: Design.Typography.family
        font.bold: true
        font.pixelSize: root.name_size
    }

    signal mission_chosen(int order)

    function owner_name(owner) {
        if (owner === "rome")
            return qsTr("Rome");
        if (owner === "carthage")
            return qsTr("Carthage");
        return qsTr("Nobody's land");
    }

    function load_map() {
        var view = map_loader.item;
        if (!view)
            return;
        battles = view.march_battles();
        var found = [];
        var provinces = view.province_labels;
        for (var i = 0; i < provinces.length; ++i)
            for (var j = 0; j < provinces[i].cities.length; ++j)
                if (town_scale[provinces[i].cities[j].name] !== undefined)
                    found.push(provinces[i].cities[j]);
        towns = found;
        apply_owners();
        refresh += 1;
    }

    // The view moves in several steps at once; the marks follow after the last.
    function moved() {
        refresh += 1;
        forget_pointer();
    }

    function forget_pointer() {
        hover_province_id = "";
        hover_battle = -1;
    }

    // The battle whose picture, standard or dot is under a point of the map.
    function battle_at(x, y) {
        var found = -1;
        var least = 1e9;
        for (var i = 0; i < layout.battles.length; ++i) {
            var mark = layout.battles[i];
            var room = 14 * Math.max(1, mark_scale);
            var on_dot = Math.hypot(x - mark.spot.x, y - mark.spot.y);
            var on_picture = mark.picture !== null && x > mark.picture.x && x < mark.picture.x + mark.picture.width * 0.85 && y > mark.picture.y + mark.picture.height * 0.2 && y < mark.picture.y + mark.picture.height;
            var on_standard = mark.next && x > mark.spot.x - 6 && x < mark.spot.x + mark.tall * 0.7 && y > mark.spot.y - mark.tall && y < mark.spot.y;
            var on_name = mark.label.shown && x > mark.label.x - 4 && x < mark.label.x + mark.label.width + 4 && y > mark.label.y && y < mark.label.y + mark.label.height;
            var far = on_dot < room ? on_dot : on_picture || on_standard || on_name ? room + on_dot : 1e9;
            if (far < least) {
                least = far;
                found = i;
            }
        }
        return found;
    }

    function apply_owners() {
        var view = map_loader.item;
        if (!view)
            return;
        var won = {};
        var states = campaign_state && campaign_state.provinces ? campaign_state.provinces : [];
        for (var i = 0; i < states.length; ++i)
            won[states[i].id] = states[i].owner === "carthage";
        var entries = [];
        var provinces = view.province_labels;
        for (var j = 0; j < provinces.length; ++j) {
            var held = provinces[j].owner === "rome" && won[provinces[j].id] ? "carthage" : provinces[j].owner;
            entries.push({
                    "id": provinces[j].id,
                    "owner": held,
                    "color": owner_colors[held] || owner_colors.neutral
                });
        }
        view.apply_province_state(entries);
    }

    // Everything drawn over the ground, worked out together so that nothing meets:
    // pictures and the standard first, then the names around them.
    readonly property var layout: arrange(refresh, battles, towns, selected_order, reached_mission, viewport.width, viewport.height, mark_scale)

    function arrange() {
        var view = map_loader.item;
        if (!view || battles.length === 0)
            return {
                "battles": [],
                "towns": []
            };
        var edge = 6;
        var room = Qt.rect(edge, edge, viewport.width - 2 * edge, viewport.height - foot - 2 * edge);
        var dot = 5 * Math.max(1, mark_scale);
        var marks = [];
        var names = [];
        var laid_battles = [];
        var laid_towns = [];
        var road = view.road_on_screen();
        for (var i = 0; i < battles.length; ++i) {
            var battle = battles[i];
            var spot = view.screen_pos_for_uv(battle.uv[0], battle.uv[1]);
            var words = battle_words[battle.mission] || [battle.name, battle.date];
            var fought = battle.order < reached_mission;
            var next = battle.order === reached_mission;
            var selected = battle.order === selected_order;
            // A battle that has not been reached yet stands there in bare plaster.
            var painted = fought || (selected && next);
            var stands_there = fought || selected;
            var where = picture_places[battle.mission][selected ? "large" : "past"];
            var width = Math.round((selected ? 196 : 92) * mark_scale);
            var height = Math.round(width * 229 / 392);
            var picture = stands_there ? Qt.rect(Math.round(spot.x - width * (0.4225 - where[0] * 0.375)), Math.round(spot.y - height * (0.82 + where[1])), width, height) : null;
            var tall = Math.round(66 * mark_scale);
            var reach = {
                "left": dot + 4,
                "right": dot + 4,
                "up": dot + 2,
                "down": dot,
                "middle": 0
            };
            if (picture) {
                var body = Qt.rect(picture.x + width * 0.06, picture.y + height * 0.24, width * 0.74, height * 0.60);
                marks.push(body);
                reach.left = Math.max(reach.left, spot.x - body.x + 4);
                reach.right = Math.max(reach.right, body.x + body.width - spot.x + 4);
                // Towers and spears stand out above the crowd.
                reach.up = spot.y - body.y + 2 + (selected ? height * 0.12 : 0);
                reach.down = Math.max(reach.down, body.y + body.height - spot.y);
                reach.middle = body.x + body.width / 2 - spot.x;
            }
            if (next) {
                marks.push(Qt.rect(spot.x - 3, spot.y - tall * 0.8, tall * 0.68, tall * 0.8));
                reach.up = Math.max(reach.up, tall * 0.8);
                reach.right = Math.max(reach.right, picture ? 0 : tall * 0.68 + 4);
            }
            marks.push(Qt.rect(spot.x - dot, spot.y - dot, 2 * dot, 2 * dot));
            var big = selected;
            var ahead = fought || next || selected ? undefined : picture_places[battle.mission].ahead;
            var metrics = big ? title_metrics : name_metrics;
            var line_width = metrics.advanceWidth(words[0]);
            names.push({
                    "rank": selected ? 0 : next ? 1 : fought ? 3 + (reached_mission - battle.order) * 0.1 : ahead ? 1.5 : 4 + battle.order * 0.1,
                    "battle": i,
                    "x": spot.x,
                    "y": spot.y,
                    "width": Math.ceil(big ? Math.max(line_width, name_metrics.advanceWidth(words[1])) : line_width) + 2,
                    "height": Math.ceil(metrics.height + (big ? name_metrics.height * 0.9 : 0)),
                    "line": name_metrics.height,
                    "reach": reach,
                    "sides": picture ? (where[2] ? [where[2]] : []).concat(selected ? ["below", "below left", "below right", "above", "right", "left"] : ["below", "above", "right", "left", "above right", "above left"]) : next ? ["below", "left", "right", "above"] : (ahead ? [ahead] : []).concat("right", "below", "left", "above"),
                    "must": selected || next
                });
            laid_battles.push({
                    "spot": spot,
                    "picture": picture,
                    "painted": painted,
                    "tall": tall,
                    "fought": fought,
                    "next": next,
                    "selected": selected,
                    "words": words
                });
        }
        for (var j = 0; j < towns.length; ++j) {
            var town = towns[j];
            var at = view.screen_pos_for_uv(town.uv[0], town.uv[1]);
            var capital = town.name === "Rome" || town.name === "Carthage";
            var letters = capital ? capital_metrics : name_metrics;
            var clear = dot + (capital ? 5 : 3);
            var visible = unit_px >= town_scale[town.name];
            laid_towns.push({
                    "spot": at,
                    "visible": visible,
                    "capital": capital
                });
            if (!visible)
                continue;
            // The road's own towns stay; the others give way to any battle.
            var stands = Qt.rect(at.x - clear, at.y - clear, 2 * clear, 2 * clear);
            var minor = town_scale[town.name] > 0;
            if (!minor)
                marks.push(stands);
            names.push({
                    "rank": capital ? 2 : 6,
                    "town": j,
                    "x": at.x,
                    "y": at.y,
                    "width": Math.ceil(letters.advanceWidth(town.display_name || town.name)) + 2,
                    "height": Math.ceil(letters.height),
                    "line": letters.height,
                    "reach": {
                        "left": clear,
                        "right": clear,
                        "up": clear - 2,
                        "down": clear - 4,
                        "middle": 0
                    },
                    "sides": ["right", "left", "below", "above", "above right", "above left"],
                    "must": false,
                    "dot": minor ? stands : null
                });
        }
        names.sort(function (a, b) {
                return a.rank - b.rank;
            });
        var placed = MapNames.set_down(names, marks, road, room);
        var quiet = [];
        for (var n = 0; n < names.length; ++n) {
            var owner = names[n].battle !== undefined ? laid_battles[names[n].battle] : laid_towns[names[n].town];
            owner.label = placed[n];
            if (placed[n].shown) {
                var pad_x = 14 + placed[n].height * 0.3;
                var pad_y = 5 + placed[n].height * 0.12;
                quiet.push(Qt.rect(placed[n].x - pad_x, placed[n].y - pad_y, placed[n].width + 2 * pad_x, placed[n].height + 2 * pad_y));
            }
        }
        return {
            "battles": laid_battles,
            "towns": laid_towns,
            "quiet": quiet
        };
    }

    function move_to(u, v) {
        // A tilted view reaches further north than south, and is wider there. A
        // pixel is kept clear of the map's own edge.
        var tilt = pitch * Math.PI / 180;
        var slant = Math.sin(tilt) / Math.sin(tilt - Math.PI / 8);
        var north = distance * (slant * Math.cos(tilt - Math.PI / 8) - Math.cos(tilt));
        var room_u = Math.max(0, 0.5 - half_width * slant * Math.cos(Math.PI / 8) - 1 / unit_px);
        pan_u = Math.max(-room_u, Math.min(room_u, u));
        pan_v = Math.max(Math.min(0, half_height - 0.4007) - foot / unit_px, Math.min(Math.max(0, 0.4007 - north - 1 / unit_px), v));
    }

    function stay_inside() {
        move_to(pan_u, pan_v);
    }

    function reset_view() {
        // From the north edge down, but never so high that Zama slips out below.
        var shown = 2 * half_height - foot / unit_px;
        zoom = 1;
        move_to(-0.5, 0.4007 - half_height - Math.max(0, 0.555 - shown));
    }

    function zoom_at(step, x, y) {
        var before = zoom;
        var next = Math.max(0.3, Math.min(furthest_zoom, zoom * step));
        var grow = (before - next) * fit_distance * 0.8284 / viewport.height;
        zoom = next;
        move_to(pan_u - (x - viewport.width / 2) * grow, pan_v - (y - viewport.height / 2) * grow);
    }

    function handle_map_key(event, pressed) {
        switch (event.key) {
        case Qt.Key_Left:
        case Qt.Key_Right:
        case Qt.Key_Up:
        case Qt.Key_Down:
            if (!event.isAutoRepeat) {
                held_keys[event.key] = pressed;
                pan_timer.running = held_keys[Qt.Key_Left] || held_keys[Qt.Key_Right] || held_keys[Qt.Key_Up] || held_keys[Qt.Key_Down] || false;
            }
            return true;
        case Qt.Key_Plus:
        case Qt.Key_Equal:
            if (pressed)
                zoom_at(0.9, viewport.width / 2, viewport.height / 2);
            return true;
        case Qt.Key_Minus:
            if (pressed)
                zoom_at(1.1, viewport.width / 2, viewport.height / 2);
            return true;
        case Qt.Key_PageUp:
        case Qt.Key_PageDown:
            if (pressed && selected_order >= 0)
                mission_chosen(Math.max(0, Math.min(battles.length - 1, selected_order + (event.key === Qt.Key_PageUp ? -1 : 1))));
            return true;
        case Qt.Key_Home:
            if (pressed)
                reset_view();
            return true;
        }
        return false;
    }

    onCampaign_stateChanged: apply_owners()
    // Both halves of the view follow the panel's size, so wait until they agree.
    onFit_distanceChanged: Qt.callLater(reset_view)
    onHalf_widthChanged: Qt.callLater(stay_inside)
    onHalf_heightChanged: Qt.callLater(stay_inside)
    Component.onCompleted: Qt.callLater(reset_view)
    onVisibleChanged: {
        held_keys = ({});
        pan_timer.running = false;
        if (visible)
            map_keys.forceActiveFocus();
    }

    FontMetrics {
        id: name_metrics
        font.family: Design.Typography.family
        font.bold: true
        font.pixelSize: root.name_size
    }
    FontMetrics {
        id: capital_metrics
        font.family: Design.Typography.family
        font.bold: true
        font.pixelSize: Math.round(root.name_size * 1.25)
    }
    FontMetrics {
        id: title_metrics
        font.family: Design.Typography.family
        font.bold: true
        font.pixelSize: root.title_size
    }

    Timer {
        id: pan_timer

        interval: 16
        repeat: true
        onTriggered: {
            var step = 0.006 * root.distance;
            var dx = (root.held_keys[Qt.Key_Left] ? 1 : 0) - (root.held_keys[Qt.Key_Right] ? 1 : 0);
            var dy = (root.held_keys[Qt.Key_Up] ? 1 : 0) - (root.held_keys[Qt.Key_Down] ? 1 : 0);
            root.move_to(root.pan_u + dx * step, root.pan_v + dy * step);
        }
    }

    Item {
        id: viewport

        anchors.fill: parent
        clip: true

        Rectangle {
            anchors.fill: parent
            color: root.plaster
        }

        Item {
            id: map_keys

            anchors.fill: parent
            Keys.onPressed: function (event) {
                event.accepted = root.handle_map_key(event, true);
            }
            Keys.onReleased: function (event) {
                event.accepted = root.handle_map_key(event, false);
            }
        }

        Loader {
            id: map_loader

            anchors.fill: parent
            active: root.visible
            onLoaded: root.load_map()

            sourceComponent: Component {
                CampaignMapView {
                    orbit_yaw: 180
                    orbit_pitch: root.pitch
                    orbit_distance: root.distance
                    pan_u: root.pan_u
                    pan_v: root.pan_v
                    terrain_height_scale: 0.085 * Math.max(0.25, 1.35 - root.zoom)
                    reached_mission: root.reached_mission
                    hover_province_id: root.hover_province_id
                    quiet_places: root.layout.quiet || []
                    onOrbit_pitch_changed: Qt.callLater(root.moved)
                    onOrbit_distance_changed: Qt.callLater(root.moved)
                    onPan_u_changed: Qt.callLater(root.moved)
                    onPan_v_changed: Qt.callLater(root.moved)
                    onTerrain_height_scale_changed: Qt.callLater(root.moved)
                    onWidthChanged: Qt.callLater(root.moved)
                    onHeightChanged: Qt.callLater(root.moved)
                }
            }
        }

        MouseArea {
            objectName: "campaignMapPointer"

            property point last: Qt.point(0, 0)
            property real dragged: 0

            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            cursorShape: pressed && dragged > 6 ? Qt.ClosedHandCursor : root.hover_battle >= 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
            onEntered: map_keys.forceActiveFocus()
            onPressed: function (mouse) {
                last = Qt.point(mouse.x, mouse.y);
                dragged = 0;
            }
            onPositionChanged: function (mouse) {
                if (pressed) {
                    root.move_to(root.pan_u + (mouse.x - last.x) / root.unit_px, root.pan_v + (mouse.y - last.y) / root.unit_px);
                    dragged += Math.abs(mouse.x - last.x) + Math.abs(mouse.y - last.y);
                    last = Qt.point(mouse.x, mouse.y);
                }
                root.hover_battle = root.battle_at(mouse.x, mouse.y);
                var info = root.hover_battle < 0 && map_loader.item ? map_loader.item.province_info_at_screen(mouse.x, mouse.y) : null;
                root.hover_province_id = info && info.id ? info.id : "";
                root.hover_province_name = info && info.name ? info.name : "";
                root.hover_province_owner = info && info.owner ? info.owner : "";
                root.hover_point = Qt.point(mouse.x, mouse.y);
            }
            onExited: root.forget_pointer()
            onClicked: function (mouse) {
                if (dragged > 6)
                    return;
                var battle = root.battle_at(mouse.x, mouse.y);
                if (battle >= 0)
                    root.mission_chosen(root.battles[battle].order);
            }
            onWheel: function (wheel) {
                root.zoom_at(wheel.angleDelta.y > 0 ? 0.9 : 1.1, wheel.x, wheel.y);
            }
        }

        Repeater {
            model: root.towns

            delegate: Item {
                id: town

                required property var modelData
                required property int index
                readonly property var mark: root.layout.towns[index]
                readonly property bool shown: !!mark && mark.visible

                anchors.fill: parent
                visible: shown && (mark.label.shown || mark.capital)

                Rectangle {
                    x: Math.round((town.shown ? town.mark.spot.x : 0) - width / 2)
                    y: Math.round((town.shown ? town.mark.spot.y : 0) - height / 2)
                    width: Math.round((town.shown && town.mark.capital ? 10 : 6) * Math.max(1, root.mark_scale))
                    height: width
                    color: !town.shown || !town.mark.capital ? root.ink : (town.modelData.name === "Rome" ? "#a93a2b" : root.road)
                    border.color: root.plaster
                    border.width: town.shown && town.mark.capital ? 2 : 1
                }

                MapName {
                    x: town.shown ? town.mark.label.x : 0
                    y: town.shown ? town.mark.label.y : 0
                    visible: town.shown && town.mark.label.shown
                    text: town.modelData.display_name || town.modelData.name
                    font.pixelSize: town.shown && town.mark.capital ? capital_metrics.font.pixelSize : root.name_size
                }
            }
        }

        Repeater {
            model: root.battles

            delegate: Item {
                id: battle

                required property var modelData
                required property int index
                readonly property var mark: root.layout.battles[index]
                readonly property bool ready: !!mark
                readonly property bool selected: ready && mark.selected
                readonly property bool fought: ready && mark.fought
                readonly property bool next: ready && mark.next
                readonly property var picture: ready ? mark.picture : null
                readonly property point spot: ready ? mark.spot : Qt.point(-999, -999)

                anchors.fill: parent
                z: selected ? 2 : 1

                Image {
                    visible: battle.picture !== null
                    source: "qrc:/assets/campaign_map/battles/" + battle.modelData.mission + (battle.ready && !battle.mark.painted ? "_bare.png" : ".png")
                    x: battle.picture ? battle.picture.x : 0
                    y: battle.picture ? battle.picture.y : 0
                    width: battle.picture ? battle.picture.width : 0
                    height: battle.picture ? battle.picture.height : 0
                    mipmap: true
                    smooth: true
                }

                Rectangle {
                    x: Math.round(battle.spot.x - width / 2)
                    y: Math.round(battle.spot.y - height / 2)
                    visible: !battle.next
                    width: Math.round((battle.fought ? 7 : 9) * Math.max(1, root.mark_scale))
                    height: width
                    radius: width / 2
                    color: battle.fought ? root.road : root.plaster
                    border.color: battle.fought ? root.plaster : root.sketch
                    border.width: battle.fought ? 1 : 2
                }

                Image {
                    visible: battle.next
                    source: "qrc:/assets/campaign_map/battles/standard.png"
                    height: battle.ready ? battle.mark.tall : 0
                    width: Math.round(height * implicitWidth / Math.max(1, implicitHeight))
                    x: Math.round(battle.spot.x - height * 0.2)
                    y: Math.round(battle.spot.y - height * 0.94)
                    mipmap: true
                    smooth: true
                }

                Column {
                    x: battle.ready ? battle.mark.label.x : 0
                    y: battle.ready ? battle.mark.label.y : 0
                    width: battle.ready ? battle.mark.label.width : 0
                    visible: battle.ready && battle.mark.label.shown

                    MapName {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: battle.ready ? battle.mark.words[0] : ""
                        color: battle.fought || battle.next || battle.selected ? root.ink : root.sketch
                        font.pixelSize: battle.selected ? root.title_size : root.name_size
                    }

                    MapName {
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: battle.selected
                        text: battle.ready ? battle.mark.words[1] : ""
                    }
                }
            }
        }

        Rectangle {
            readonly property var hovered: root.hover_battle >= 0 ? root.layout.battles[root.hover_battle] : null
            readonly property real from_x: hovered ? hovered.spot.x : root.hover_point.x
            readonly property real from_y: hovered ? hovered.spot.y : root.hover_point.y

            objectName: "campaignMapTip"
            visible: (hovered !== null && !hovered.selected) || root.hover_province_id !== ""
            x: Math.min(parent.width - width - 8, from_x + 18)
            y: Math.min(parent.height - root.foot - height - 8, from_y + 14)
            width: tip.implicitWidth + 20
            height: tip.implicitHeight + 10
            color: root.plaster
            z: 3

            Text {
                id: tip

                anchors.centerIn: parent
                text: parent.hovered ? parent.hovered.words.join(", ") : [root.hover_province_name, root.owner_name(root.hover_province_owner)].join(", ")
                color: root.ink
                font.family: Design.Typography.family
                font.bold: true
                font.pixelSize: root.name_size
            }
        }
    }
}
