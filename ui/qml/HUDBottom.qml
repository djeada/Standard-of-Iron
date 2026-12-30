import QtQuick 2.15
import QtQuick.Window 2.15
import StandardOfIron 1.0
import StandardOfIron.Core 1.0
import StandardOfIron.Design 1.0 as Design

// The low wall at the foot of the screen. From left to right it carries the map with the
// task, the stores, the men, the builders without work, then what is selected, the orders
// it can be given and what it can make. It is only as long as what it carries.
Item {
    id: wall

    property string current_command_mode: "normal"
    property int selection_tick
    property bool has_movable_units
    property bool game_is_paused: false
    property real current_speed: 1
    property bool speed_locked: false
    property bool objectives_visible: false
    property bool camera_legend_visible: false
    property string watch_target: ""
    // What there is to tell of the match as a whole.
    required property StateBook facts

    signal command_mode_changed(string mode)
    signal recruit_unit(string unit_type)
    signal unit_profile_requested(string unit_type, string nation, bool from_selection)
    signal pause_toggled
    signal speed_changed(real speed)
    signal help_requested
    signal objectives_toggled
    signal camera_legend_toggled
    signal economy_help_requested

    readonly property bool ready: typeof game !== 'undefined' && game !== null
    readonly property string nation: ready && game.local_player_nation ? game.local_player_nation : ""
    readonly property real natural_unit: WallStyle.unit_for(Window.height > 0 ? Window.height : 1080)
    // The map and command targets never inherit the selection's fit factor.
    readonly property real dock_unit: Math.min(natural_unit, Math.max(0.45, width / 1520))
    readonly property real dock_width: map_stone.width + (order_grid.visible ? order_grid.width : 0)
    // Only the remaining stones fold and shrink.
    property real shrink: 1
    readonly property real unit: natural_unit * shrink

    readonly property var placement: ready && game.placement ? game.placement : null

    // Zero while everything fits; with every step something is drawn closer together: the
    // men, then squads of one kind and the stores, then the words, then the stores of a crew,
    // and at last the names go and only the figures and their keys are left.
    // What a step does is asked of the step and never of the wall as it stands, or the wall
    // would swing between two lengths.
    property int fold: 0
    readonly property var men_at: [30, 15, 15, 15, 6, 4]
    readonly property bool few_squads: book.selection_count > 1 && book.selection_count <= 6

    function by_unit_at(level) {
        return wall.few_squads && level < 2;
    }

    function short_words_at(level) {
        return level >= 3;
    }

    function nameless_at(level) {
        return level >= 5;
    }

    // The wall turns its page: the words of the game itself in place of the match.
    property bool more_open: false

    // While men are selected, whom they fight; else the one thing that was clicked.
    readonly property var inspected: !ready || !game.activity ? null : book.selection_count > 0 ? game.activity.selection_target : game.activity.inspect_target
    readonly property bool inspecting: !!inspected && inspected.valid === true
    // What the building being placed costs, for the note beside its site.
    readonly property var site_costs: {
        const placed = wall.placement ? wall.placement.pending_builder_construction_type || wall.placement.pending_building_type || "" : "";
        const offer = placed ? offer_book.offers.find(offer => offer.site === true && offer.key === placed) : null;
        return offer ? offer.costs : [];
    }
    readonly property bool crew_selected: (selection_tick, offer_book.has_selected_type("builder"))
    readonly property bool choosing_site: crew_selected && (current_command_mode === "build" || (placement !== null && placement.is_placing_construction === true) || book.tutorialFocusRegion === "production")
    readonly property bool offers_open: !more_open && offer_keys.length > 0 && (!crew_selected || choosing_site)
    // The stores matter to whoever builds, recruits or trades; soldiers can do without.
    readonly property bool stores_needed: !has_movable_units || crew_selected

    readonly property real standing_height: Math.max(Math.round((WallStyle.stone_height + WallStyle.rise) * natural_unit), order_grid.visible ? order_grid.height : 0, offer_grid.visible ? offer_grid.height : 0)
    readonly property rect map_zone: Qt.rect(map_stone.map_zone.x, row.y + map_stone.map_zone.y, map_stone.map_zone.width, map_stone.map_zone.height)
    readonly property bool map_drag_active: map_stone.map_drag_active

    property int focused_group: -1

    function cycle_subgroup(reverse) {
        const count = book.selection_groups.length;
        if (count < 2) {
            wall.focused_group = -1;
            return false;
        }
        wall.focused_group = wall.focused_group < 0 ? 0 : (wall.focused_group + (reverse ? -1 : 1) + count) % count;
        book.say(qsTr("Sub-group: %1 (Shift+Tab)").arg(book.selection_groups[wall.focused_group].name));
        return true;
    }

    function invoke_command_by_id(command_id) {
        return book.invoke_command_by_id(command_id);
    }

    function trigger_production_slot(slot_index, bare_digit) {
        return offer_book.trigger_hotkey_slot(slot_index, bare_digit === true);
    }

    function refuse(reason) {
        book.refuse(reason);
    }

    function blocks_pointer(px, py) {
        for (let i = 0; i < row.children.length; ++i) {
            const stone = row.children[i];
            // Among the stones are the repeaters that lay them.
            if (stone.rise === undefined || !stone.visible)
                continue;
            const at = stone.mapFromItem(wall, px, py);
            if (at.x >= 0 && at.x < stone.width && (stone.covers ? stone.covers(at.x, at.y) : at.y >= -stone.rise * stone.unit))
                return true;
        }
        return false;
    }

    // --- How the stones are laid -------------------------------------------------------
    function measure(level) {
        let total = 0;
        for (let i = 0; i < row.children.length; ++i) {
            if (row.children[i].width_at)
                total += row.children[i].width_at(level);
        }
        return total;
    }

    function lay_stones() {
        const room = (wall.width - wall.dock_width) / wall.natural_unit - 90;
        if (room <= 0)
            return;
        // First the men stand closer, then what is offered is laid in more rows, and only
        // then do the stores go. Nothing that is offered is ever left out.
        const settings = [];
        for (const rows of offer_grid.rows_to_try)
            for (const fold of [0, 1, 2, 3])
                settings.push({
                        "rows": rows,
                        "fold": fold
                    });
        const most_rows = offer_grid.rows_to_try[offer_grid.rows_to_try.length - 1];
        for (const fold of wall.offers_open ? [4] : [4, 5])
            settings.push({
                    "rows": most_rows,
                    "fold": fold
                });
        const length_of = setting => wall.measure(setting.fold) + offer_grid.length_in(setting.rows);
        const setting = settings.find(setting => length_of(setting) <= room) || settings[settings.length - 1];
        const shrink = Math.max(0.6, Math.min(1, room / length_of(setting)));
        offer_grid.rows = setting.rows;
        wall.fold = setting.fold;
        if (Math.abs(shrink - wall.shrink) > 0.02 || shrink === 1)
            wall.shrink = shrink;
    }

    function relay() {
        Qt.callLater(wall.lay_stones);
    }

    // A stone stays the same item for as long as the same thing is offered on it, so a
    // held click survives the polls that bring its numbers up to date.
    property var offer_keys: []
    // Every order the selection can be given, and those that are shown: a crew that is
    // choosing what to build needs the room.
    property var given_ids: []
    readonly property var order_ids: choosing_site ? given_ids.filter(id => id === "build") : given_ids

    function follow_offers() {
        const keys = offer_book.offers.map(offer => offer.key);
        if (keys.join() !== wall.offer_keys.join())
            wall.offer_keys = keys;
    }

    function follow_orders() {
        const own = wall.has_movable_units ? book.primaryCommands : [];
        const ids = own.concat(book.contextualCommands).map(entry => entry.id);
        if (ids.join() !== wall.given_ids.join())
            wall.given_ids = ids;
    }

    onWidthChanged: relay()
    onDock_widthChanged: relay()
    onNatural_unitChanged: relay()
    onHas_movable_unitsChanged: follow_orders()
    onOffers_openChanged: relay()
    onOffer_keysChanged: relay()
    onOrder_idsChanged: relay()
    onMore_openChanged: relay()
    onFew_squadsChanged: relay()
    Component.onCompleted: {
        follow_offers();
        follow_orders();
        relay();
    }

    OrderBook {
        id: book

        objectName: "orderBook"

        current_command_mode: wall.current_command_mode
        selection_tick: wall.selection_tick
        has_movable_units: wall.has_movable_units
        onCommand_mode_changed: function (mode) {
            wall.command_mode_changed(mode);
        }
        onPrimaryCommandsChanged: wall.follow_orders()
        onContextualCommandsChanged: wall.follow_orders()
        onSelection_countChanged: {
            wall.focused_group = -1;
            if (selection_count > 0)
                wall.more_open = false;
            wall.relay();
        }
    }

    OfferBook {
        id: offer_book

        objectName: "offerBook"

        selection_tick: wall.selection_tick
        build_mode_active: wall.current_command_mode === "build"
        placing_rally: wall.ready && game.cursor_mode === "place_barracks_rally"
        production: wall.ready ? game.production : null
        placement: wall.ready ? game.placement : null
        player_state: wall.ready ? game.selected_player_state : null
        onOffersChanged: wall.follow_offers()
        onRecruit_unit: function (unit_type) {
            wall.recruit_unit(unit_type);
        }
        onRally_mode_toggled: {
            if (placing_rally)
                game.commander.cancel_barracks_rally();
            else
                game.commander.begin_barracks_rally();
        }
        onBuilder_construction: function (item_type) {
            game.placement.start_builder_construction(item_type);
        }
    }

    TroopReport {
        id: report

        groups: book.selection_groups
        unit_count: book.selection_count
        formation: wall.ready && game.placement && game.placement.selected_formation_status ? game.placement.selected_formation_status : ({})
        profile_lookup: wall.ready && game.activity && game.activity.unit_profile ? game.activity.unit_profile : null
        researching: {
            const study = offer_book.research;
            return !!((study.housing && study.housing.selected) || (study.masonry && study.masonry.selected));
        }
    }

    // --- The stones --------------------------------------------------------------------
    component Stone: WallStone {
        property bool shown: true
        // The step of folding at which it goes.
        property int goes_at: 9

        function width_at(level) {
            return shown_at(level) ? implicitWidth / unit : 0;
        }

        function shown_at(level) {
            return shown && level < goes_at;
        }

        unit: wall.unit
        y: row.height - height
        nation: wall.nation
        visible: shown_at(wall.fold)
        onImplicitWidthChanged: wall.relay()
        onShownChanged: wall.relay()
    }

    component Squad: SquadStone {
        id: squad

        property bool shown: true
        // A squad for itself, as long as there is room for each; else its kind.
        property bool single: false

        function shown_at(level) {
            return shown && single === wall.by_unit_at(level);
        }

        readonly property bool nameless: wall.nameless_at(wall.fold)

        function width_at(level) {
            const men = least_width_of(wall.men_at[level]);
            if (!shown_at(level))
                return 0;
            return wall.nameless_at(level) ? men : Math.max(nameless ? length_with(called) : words_width / unit + 24, men);
        }

        called: group.name || ""
        words: nameless ? "" : called
        small_words: nameless ? String(group.soldiers || group.count || "") : tally
        tooltip.title: nameless ? called : ""

        unit: wall.unit
        nation: wall.nation
        y: row.height - height
        most_width: 170
        most_men: wall.men_at[wall.fold]
        visible: shown_at(wall.fold)
        onWords_widthChanged: wall.relay()
        onShownChanged: wall.relay()
        tooltip.summary: tooltip.visible ? report.group_summary(group) : ""
        tooltip.details: tooltip.visible ? report.group_facts(group) : []
        tooltip.status: qsTr("Double-click to look at them. Right-click to read what they are for.")
    }

    // Where an order stands among the others.
    component OrderPlace: WallTile {
        required property int place

        unit: order_grid.unit
        nation: wall.nation
        width: order_grid.cell_width
        height: order_grid.cell_height
        x: (place % order_grid.columns) * width
        y: order_grid.height - (1 + order_grid.rows.indexOf(Math.floor(place / order_grid.columns))) * height
        pattern: place + 2
        niche: 56
    }

    Row {
        id: row

        anchors.left: parent.left
        anchors.bottom: parent.bottom
        height: Math.round(WallStyle.stone_height * wall.dock_unit)

        MapStone {
            id: map_stone

            readonly property bool has_target: wall.facts.missionStaged && game.mission.active_has_target

            objectName: "mapStone"
            unit: wall.dock_unit
            nation: wall.nation
            facts: wall.facts
            game_is_paused: wall.game_is_paused
            current_speed: wall.current_speed
            speed_locked: wall.speed_locked
            has_more: true
            more_open: wall.more_open
            watch_target: wall.watch_target
            tutorial_pins: book.tutorial && book.tutorial.active ? book.tutorial.focus_points : []
            map_pointed_out: book.tutorialFocusRegion === "minimap"
            words: [wall.facts.primaryObjectiveText, wall.facts.objectiveCompactText].filter(part => part !== "").join("  ")
            live: wall.facts.objectivesAvailable
            about: wall.facts.objective_tooltip(has_target)
            tooltip.summary: about
            tooltip.status: qsTr("Right-click for every objective and defeat condition") + " (O)"
            onImplicitWidthChanged: wall.relay()
            onPause_toggled: wall.pause_toggled()
            onSpeed_changed: function (speed) {
                wall.speed_changed(speed);
            }
            onMore_toggled: wall.more_open = !wall.more_open
            onTaken: function (button) {
                if (has_target && button === Qt.LeftButton)
                    game.mission.focus_active_stage();
                else
                    wall.objectives_toggled();
            }

            Design.IronSpotlight {
                parent: map_stone
                active: ["speed", "camera", "objective"].includes(book.tutorialFocusRegion)
            }
        }

        // Every order has a place of its own, so that none slips away under a pointer that is
        // on its way to it. Where nothing can be ordered the wall is bare stone, as long as
        // something stands on it or beyond it; a row that nobody needs is not laid.
        Item {
            id: order_grid

            readonly property var places: ["attack", "guard", "patrol", "hold", "stop", "formation", "lead_commander", "build", "collect", "auto_gather", "repair", "dismantle", "deliver", "heal", "divide", "join", "rally", "aura", "gate", "roll_stones", "cross_raft"]
            readonly property int columns: 7
            // The rows that are in use, from the ground up, and how long each has to be to
            // carry the one above it.
            readonly property var rows: [0, 1, 2].filter(row => wall.given_ids.some(id => row_of(id) === row))
            readonly property var lengths: {
                const own = rows.map(row => Math.max(0, ...wall.order_ids.filter(id => row_of(id) === row).map(id => column_of(id) + 1)));
                return own.map((length, index) => Math.max(...own.slice(index)));
            }
            readonly property var bare_places: [].concat(...lengths.map((length, index) => [...Array(length).keys()].map(column => rows[index] * columns + column))).filter(place => !wall.order_ids.includes(places[place]))
            readonly property int cell_width: Math.round(WallStyle.order_tile.width * unit)
            readonly property int cell_height: Math.round(WallStyle.order_tile.height * unit)
            readonly property real unit: wall.dock_unit
            readonly property real rise: 0

            function row_of(id) {
                return Math.floor(places.indexOf(id) / columns);
            }

            function column_of(id) {
                return places.indexOf(id) % columns;
            }

            function covers(x, y) {
                return x < cell_width * (lengths[Math.floor((height - y) / cell_height)] || 0);
            }

            visible: !wall.more_open && wall.order_ids.length > 0
            width: cell_width * (lengths[0] || 0)
            height: cell_height * lengths.filter(length => length > 0).length
            y: row.height - height

            Repeater {
                model: order_grid.bare_places

                delegate: OrderPlace {
                    required property int modelData

                    objectName: "bare_stone"
                    place: modelData
                    niche: 0
                    live: false
                    Accessible.ignored: true
                }
            }

            Repeater {
                model: wall.order_ids

                delegate: OrderPlace {
                    id: order

                    required property string modelData
                    readonly property var entry: book.command_by_id(modelData)
                    readonly property var face: (book.action_states, book.current_command_mode, book.face_of(entry))
                    readonly property string status: face.placing ? (modelData === "build" ? qsTr("Choose one") : qsTr("Pick a target")) : face.status || face.coverage || ""

                    objectName: "order_" + modelData
                    place: order_grid.places.indexOf(modelData)
                    picture: "orders/" + modelData
                    painted: face.cooldown > 0 ? 1 - face.cooldown : possible || face.passive ? 1 : 0
                    otherwise: Design.Icons.command(modelData)
                    called: face.label
                    words: face.short_label
                    key_word: face.hotkey
                    possible: !face.blocked
                    chosen: face.active || face.placing
                    pointed_out: book.tutorial_spotlights(modelData)
                    about: possible ? entry.hint || "" : face.reason
                    tooltip.title: face.label
                    tooltip.hotkey: face.hotkey
                    tooltip.summary: entry.hint || ""
                    tooltip.details: tooltip.visible ? face.details : []
                    tooltip.status: status
                    tooltip.warning: possible ? "" : face.reason
                    onTaken: {
                        Design.UiSound.activate();
                        book.invoke_command(entry);
                    }
                    onRefused: {
                        Design.UiSound.warning();
                        book.refuse(face.reason);
                    }
                }
            }
        }

        // --- The words of the game itself
        Repeater {
            model: wall.more_open ? [{
                    "key": "objectives",
                    "words": qsTr("Objectives"),
                    "hotkey": "O",
                    "about": qsTr("Show every objective and defeat condition"),
                    "needs_task": true
                }, {
                    "key": "follow",
                    "words": qsTr("Follow"),
                    "hotkey": "",
                    "about": qsTr("Follow the selection with the camera")
                }, {
                    "key": "camp",
                    "words": qsTr("To the camp"),
                    "hotkey": InputBindings.display_shortcut_for("rts.camera_reset"),
                    "about": qsTr("Return the camera to your camp (%1)").arg(InputBindings.display_shortcut_for("rts.camera_reset"))
                }, {
                    "key": "camera",
                    "words": qsTr("Camera"),
                    "hotkey": "",
                    "about": qsTr("Show how to move the camera")
                }, {
                    "key": "economy",
                    "words": qsTr("Goods and houses"),
                    "hotkey": "",
                    "about": qsTr("Resource and building guide")
                }, {
                    "key": "manual",
                    "words": qsTr("Field manual"),
                    "hotkey": "F1",
                    "about": qsTr("Open the field manual (help)")
                }] : []

            delegate: Stone {
                required property var modelData
                required property int index

                objectName: "moreStone_" + modelData.key
                pattern: index + 1
                rise: 0
                shown: !modelData.needs_task || wall.facts.objectivesAvailable
                words: modelData.words
                small_words: modelData.hotkey
                about: modelData.about
                tooltip.summary: about
                chosen: modelData.key === "follow" && !!game.camera && game.camera.following_selection === true
                onTaken: {
                    Design.UiSound.activate();
                    switch (modelData.key) {
                    case "objectives":
                        wall.objectives_toggled();
                        break;
                    case "follow":
                        game.camera.follow_selection(!game.camera.following_selection);
                        break;
                    case "camp":
                        game.camera.reset();
                        break;
                    case "camera":
                        wall.camera_legend_toggled();
                        break;
                    case "economy":
                        wall.economy_help_requested();
                        break;
                    case "manual":
                        wall.help_requested();
                        break;
                    }
                    wall.more_open = false;
                }
            }
        }

        // --- The time that is left, and who comes next
        Stone {
            objectName: "clockStone"
            pattern: 1
            least_width: 86
            rise: 0
            live: false
            shown: wall.facts.timed && !wall.more_open
            words: wall.facts.countdown(wall.facts.seconds_left)
            small_words: qsTr("left")
            pressing: wall.facts.seconds_left <= 60
            about: qsTr("Time left: %1").arg(words)
            tooltip.summary: about
        }

        Stone {
            id: wave_stone

            objectName: "waveStone"
            pattern: 2
            least_width: 110
            live: false
            shown: wall.facts.waves !== null && !wall.more_open
            words: wall.facts.wave_words
            small_words: wall.facts.wave_number
            pressing: wall.facts.wave_near
            chosen: wall.facts.wave_near
            about: qsTr("The next enemy wave. He is painted as it draws near.")
            tooltip.summary: about

            Miniature {
                x: -width / 2
                y: below_feet - height
                unit: wall.unit
                picture: "troops/swordsman"
                nation: WallStyle.builders_of(wall.nation) === "carthage" ? "roman_republic" : "carthage"
                painted: !wall.facts.waves || wall.facts.waves.state === "complete" ? 0 : wall.facts.wave_near ? 1 : 1 - Math.min(1, wall.facts.waves.seconds_until_next / 90)
            }
        }

        // --- The stores: a log is a hundred wood
        Repeater {
            model: EconomyGuide.resourceOrder

            delegate: Stone {
                id: store

                required property string modelData
                required property int index
                readonly property var entry: wall.facts.resource_entry(modelData)
                readonly property int held: entry ? entry.amount || 0 : 0
                readonly property int short_of: entry && entry.shortfall > 0 ? entry.shortfall : 0

                objectName: "store_" + modelData
                pattern: index + 1
                least_width: Math.max(86, small_length(small_words))
                goes_at: wall.stores_needed ? 4 : 2
                shown: entry !== null && !wall.facts.convoyEscort && !wall.more_open
                words: String(held)
                small_words: EconomyGuide.resource_label(modelData)
                pressing: short_of > 0
                about: EconomyGuide.resource_tooltip(entry)
                tooltip.title: EconomyGuide.resource_label(modelData)
                tooltip.summary: about
                onTaken: wall.economy_help_requested()

                Miniature {
                    x: -width / 2
                    y: below_feet - height
                    unit: wall.unit
                    picture: "goods/" + store.modelData + "_" + Math.max(1, Math.min(9, Math.ceil(store.held / 100)))
                    painted: store.held > 0 ? 1 : 0
                    otherwise: Design.Icons.resource(store.modelData)
                }
            }
        }

        Stone {
            objectName: "menStone"
            pattern: 2
            least_width: Math.max(94, small_length(small_words))
            goes_at: wall.stores_needed ? 4 : 2
            shown: !wall.facts.convoyEscort && !wall.more_open
            words: String(wall.facts.manpower())
            small_words: qsTr("of %1").arg(wall.facts.manpower_cap())
            about: wall.facts.manpower_tooltip()
            tooltip.title: qsTr("Manpower")
            tooltip.summary: about
            tooltip.details: tooltip.visible && wall.ready ? [report.fact(qsTr("Players"), wall.facts.owners_tooltip()), report.fact(qsTr("Enemies defeated"), game.enemy_troops_defeated)] : []
            tooltip.status: qsTr("Click for your next production building (%1). Right-click to go there as well.").arg(InputBindings.display_shortcut_for("rts.cycle_production_building"))
            onTaken: function (button) {
                wall.facts.cycle_production_building(button === Qt.RightButton);
            }

            Miniature {
                x: -width / 2
                y: below_feet - height
                unit: wall.unit * 0.86
                picture: "troops/swordsman"
                nation: wall.nation
            }
        }

        Stone {
            objectName: "idleStone"
            pattern: 3
            least_width: Math.max(94, small_length(small_words))
            goes_at: 2
            shown: wall.facts.idle_builders > 0 && !wall.facts.convoyEscort && !wall.more_open && !wall.crew_selected
            words: String(wall.facts.idle_builders)
            small_words: qsTr("idle")
            about: qsTr("%1 idle builders. Click to select them; click again to look at them (%2).").arg(wall.facts.idle_builders).arg(InputBindings.display_shortcut_for("rts.select_idle_builders"))
            tooltip.title: qsTr("Idle builders")
            tooltip.summary: about
            onTaken: wall.facts.select_idle_builders()

            Miniature {
                x: -width / 2
                y: below_feet - height
                unit: wall.unit
                picture: "notices/idle_builder"
                nation: wall.nation
                otherwise: Design.Icons.unit("builder", wall.nation)
            }
        }

        // --- What is selected: each troop for itself while they are few, else each kind
        Repeater {
            model: wall.few_squads && wall.ready ? game.selected_units_model : 0

            delegate: Squad {
                required property var model
                required property int index

                objectName: "unitStone_" + index
                single: true
                pattern: index
                shown: !wall.more_open
                group: ({
                        "typeKey": model.unit_type,
                        "name": model.name,
                        "nation": model.nation,
                        "count": 1,
                        "soldiers": model.soldiers,
                        "maxSoldiers": model.max_soldiers,
                        "health": model.health_ratio,
                        "stamina": model.stamina_ratio,
                        "canRun": model.can_run,
                        "activity": model.activity,
                        "activityState": model.activity_state,
                        "veteranCount": model.veteran ? 1 : 0
                    })
                onTaken: function (button) {
                    if (button === Qt.RightButton)
                        wall.unit_profile_requested(group.typeKey, group.nation, true);
                    else
                        game.orders.select_unit_by_id(model.unit_id);
                }
                onDouble_taken: game.camera.center_on_unit(model.unit_id)
            }
        }

        Repeater {
            model: book.selection_groups.length

            delegate: Squad {
                required property int index

                objectName: "groupStone_" + index
                pattern: index
                shown: !wall.more_open
                group: book.selection_groups[index] || ({})
                chosen: wall.focused_group === index
                onTaken: function (button) {
                    if (button === Qt.RightButton)
                        wall.unit_profile_requested(group.typeKey, group.nation, true);
                    else if (book.selection_groups.length > 1)
                        game.orders.select_by_type(group.typeKey);
                }
                onDouble_taken: game.camera.center_on_selection()
            }
        }

        // --- The one thing that is looked at, or whom the selected men fight
        Stone {
            id: looked_at

            readonly property var info: wall.inspecting && wall.inspected.isBuilding === true ? wall.inspected : ({})
            readonly property string kind: info.typeKey || ""
            readonly property var house: info.isOwn === true ? offer_book.house : ({})

            objectName: "inspectedStone"
            pattern: 1
            least_width: 150
            shown: info.isBuilding === true && !wall.more_open
            words: info.name || ""
            small_words: house.line || (info.isOwn ? "" : report.side_of(info) + " · ") + report.percent(info.healthRatio)
            pressing: house.short === true
            about: wall.inspecting ? report.inspected_summary(info) : ""
            tooltip.summary: about
            tooltip.details: tooltip.visible ? report.inspected_facts(info).concat(house.facts || []) : []
            tooltip.warning: house.advice || ""
            tooltip.status: info.allyCall === "attack" ? qsTr("Click to ask your allies to attack it.") : info.allyCall === "defend" && kind !== "barracks" ? qsTr("Click to ask your allies to defend it.") : ""
            onTaken: {
                if (info.allyCall)
                    game.production.call_allies(info.id);
            }

            Miniature {
                x: -width / 2
                y: below_feet - height
                unit: wall.unit
                room: WallStyle.alone
                picture: looked_at.kind !== "" ? "buildings/" + looked_at.kind : ""
                nation: looked_at.info.nation || wall.nation
                painted: looked_at.info.healthRatio === undefined ? 1 : looked_at.info.healthRatio
                otherwise: Design.Icons.unit(looked_at.kind, looked_at.info.nation || "")
            }
        }

        Squad {
            objectName: "inspectedTroops"
            pattern: 1
            shown: wall.inspecting && wall.inspected.isBuilding !== true && !wall.more_open
            group: shown ? wall.troop_record(wall.inspected) : ({})
            tooltip.summary: tooltip.visible && wall.inspecting ? report.inspected_summary(wall.inspected) : ""
            tooltip.details: tooltip.visible && wall.inspecting ? report.inspected_facts(wall.inspected) : []
            onTaken: wall.unit_profile_requested(group.typeKey, group.nation, false)
        }

        // --- What the selected house or crew can make: all of it at once, all of one size
        Item {
            id: offer_grid

            objectName: "offerGrid"

            readonly property int count: wall.offer_keys.length
            // Three prices fit under a picture; where something costs a fourth all are longer.
            readonly property int dearest: Math.max(0, ...offer_book.offers.map(offer => (offer.costs || []).length))
            readonly property real tile_length: WallStyle.offer_tile.width + 42 * Math.max(0, dearest - 3)
            // A row is not longer than the eye can take in, and the wall not higher than the map.
            readonly property var rows_to_try: wall.offers_open ? [1, 2, 3].filter(rows => rows === 3 || Math.ceil(count / rows) <= 10).filter(rows => rows === 1 || Math.ceil(count / rows) < Math.ceil(count / (rows - 1))) : [1]
            property int rows: 1
            readonly property int columns: Math.ceil(count / rows)
            // The row that is not full lies on top.
            readonly property int spare: rows * columns - count
            readonly property int cell_width: Math.round(tile_length * unit)
            readonly property int cell_height: Math.round(WallStyle.offer_tile.height * unit)
            readonly property real unit: wall.unit
            readonly property real rise: 0

            function length_in(rows) {
                return wall.offers_open ? Math.ceil(count / rows) * tile_length : 0;
            }

            function covers(x, y) {
                return y >= cell_height || y >= 0 && x < (columns - spare) * cell_width;
            }

            visible: wall.offers_open
            width: cell_width * columns
            height: cell_height * rows
            y: row.height - height
            onTile_lengthChanged: wall.relay()
            // Laid before they are first seen, not one long row for the length of a frame.
            onRows_to_tryChanged: wall.lay_stones()

            Repeater {
                model: wall.offer_keys

                delegate: WallTile {
                    id: offer_stone

                    required property string modelData
                    required property int index
                    readonly property int place: index < offer_grid.columns - offer_grid.spare ? index : index + offer_grid.spare
                    readonly property var offer: offer_book.offers[index] || ({})

                    objectName: "offer_" + modelData
                    unit: offer_grid.unit
                    nation: wall.nation
                    width: offer_grid.cell_width
                    height: offer_grid.cell_height
                    x: (place % offer_grid.columns) * width
                    y: Math.floor(place / offer_grid.columns) * height
                    pattern: index
                    niche: 66
                    words_at: 89
                    words_height: 33
                    small_words_at: 114
                    letters: 22
                    picture: offer.picture ? offer.group + "/" + offer.picture + (offer.pieces ? "_" + offer.pieces : "") : ""
                    picture_nation: offer.nation || wall.nation
                    painted: offer.making >= 0 ? offer.making : possible || offer.done ? 1 : 0
                    otherwise: Design.Icons.unit(offer.picture || "", offer.nation || "")
                    waiting: offer.waiting || 0
                    words: offer.label || ""
                    small_words: offer.note || ""
                    key_word: offer.hotkey || ""
                    costs: offer.note ? [] : offer.costs || []
                    possible: offer.enabled === true || offer.repeating === true
                    chosen: offer.chosen === true || offer.repeating === true || (offer.site === true && wall.placement !== null && wall.placement.is_placing_construction === true && wall.placement.pending_builder_construction_type === offer.key)
                    pointed_out: book.tutorialFocusRegion === "production" && !!offer.slot && possible
                    about: possible ? offer.tooltip || "" : offer.reason || ""
                    tooltip.hotkey: offer.hotkey || ""
                    tooltip.summary: (offer.repeating ? qsTr("Recruiting on repeat. Ctrl-click to stop.") + "\n" : "") + (offer.tooltip || "")
                    tooltip.warning: possible ? "" : offer.reason || ""
                    tooltip.status: offer.unit_type ? qsTr("Right-click to read what they are for.") : ""
                    onTaken: function (button) {
                        if (button === Qt.RightButton && offer.unit_type)
                            wall.unit_profile_requested(offer.unit_type, offer.nation || "", false);
                        else
                            offer_book.take(offer);
                    }
                    onRefused: {
                        Design.UiSound.warning();
                        book.refuse(offer.reason);
                    }
                }
            }
        }
    }

    function troop_record(info) {
        return {
            "typeKey": info.typeKey,
            "name": info.name,
            "nation": info.nation,
            "count": 1,
            "soldiers": info.soldiers,
            "maxSoldiers": info.maxSoldiers !== undefined ? info.maxSoldiers : info.max_soldiers,
            "health": info.healthRatio
        };
    }

    WallEnd {
        anchors.bottom: parent.bottom
        anchors.left: row.right
        unit: wall.unit
        nation: wall.nation
    }

    // Where the stores had to make room, what is left in them is written over the map.
    Row {
        id: stores_line

        objectName: "storesLine"
        x: map_stone.map_zone.x
        y: wall.map_zone.y - height - 6 * wall.unit
        spacing: 16 * wall.unit
        visible: wall.stores_needed && wall.fold >= 4 && !wall.more_open && !wall.facts.convoyEscort

        Repeater {
            model: stores_line.visible ? EconomyGuide.resourceOrder.concat("reserve") : []

            delegate: Row {
                id: left_of

                required property string modelData
                readonly property var entry: modelData === "reserve" ? ({
                        "amount": wall.facts.manpower(),
                        "shortfall": 0
                    }) : wall.facts.resource_entry(modelData)

                visible: entry !== null
                spacing: 4 * wall.unit

                Image {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.round(28 * wall.unit)
                    height: width
                    source: "qrc:/assets/visuals/miniatures/costs/" + left_of.modelData + ".png"
                    fillMode: Image.PreserveAspectFit
                    mipmap: true
                }

                Lime {
                    text: left_of.entry ? String(left_of.entry.amount || 0) : ""
                    refused: !!left_of.entry && left_of.entry.shortfall > 0
                    font.pixelSize: Design.Typography.painted(25, wall.unit)
                }
            }
        }
    }

    // What an order still needs, or why it was refused: one line over the wall.
    Lime {
        id: word_line

        objectName: "wallLine"
        // An open "Build" asks on its own stone.
        readonly property bool wants_target: wall.current_command_mode !== "normal" && wall.current_command_mode !== "build"
        readonly property bool wants_site: wall.placement !== null && wall.placement.is_placing_construction === true
        readonly property string asks: wants_site ? book.placing_text(wall.placement.pending_builder_construction_type || wall.placement.pending_building_type || "") : wants_target ? book.command_banner_text() : ""

        x: Math.max(map_stone.map_right + 24 * wall.unit, Math.min(row.width - width, wall.width - width - 24 * wall.unit))
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.max(order_grid.visible ? order_grid.height : 0, offer_grid.visible ? offer_grid.height : 0, Math.round((WallStyle.stone_height + WallStyle.rise - 14) * wall.unit)) + Design.Metrics.space4
        visible: text !== ""
        text: book.recent_order_text !== "" ? book.recent_order_text : asks !== "" ? asks.replace(/\.$/, "") + "  ·  " + qsTr("Right-click to cancel") : ""
        refused: book.recent_order_text !== "" && !book.recent_order_accepted
        font.pixelSize: Design.Typography.painted(25, wall.unit)
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
}
