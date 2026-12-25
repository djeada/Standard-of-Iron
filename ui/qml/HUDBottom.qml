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
    // A crowded wall is built of smaller stones in the end.
    property real shrink: 1
    readonly property real unit: natural_unit * shrink

    readonly property var placement: ready && game.placement ? game.placement : null

    // Zero while everything fits; with every step something is drawn closer together: the
    // men, then squads of one kind and the stores, then the words, then the stores of a crew.
    // What a step does is asked of the step and never of the wall as it stands, or the wall
    // would swing between two lengths.
    property int fold: 0
    readonly property var men_at: [30, 15, 15, 15, 6]
    readonly property bool few_squads: book.selection_count > 1 && book.selection_count <= 6

    function by_unit_at(level) {
        return wall.few_squads && level < 2;
    }

    function short_words_at(level) {
        return level >= 3;
    }

    // The wall turns its page: the words of the game itself in place of the match.
    property bool more_open: false

    readonly property var inspected: ready && game.activity ? game.activity.inspect_target : null
    readonly property bool inspecting: book.selection_count === 0 && !!inspected && inspected.valid === true
    readonly property var target: ready && game.activity ? game.activity.selection_target : null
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

    readonly property real standing_height: Math.round((WallStyle.stone_height + WallStyle.rise) * unit)
    readonly property rect map_zone: Qt.rect(map.x, map.y, map.width, map.height)
    readonly property bool map_drag_active: map.pressed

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
            if (!stone.shown || !stone.visible)
                continue;
            const at = stone.mapFromItem(wall, px, py);
            if (at.x >= 0 && at.x < stone.width && at.y >= -stone.rise * wall.unit)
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
        const room = wall.width / wall.natural_unit - 90;
        if (room <= 0)
            return;
        let offered = 0;
        for (let i = 0; i < offer_stones.count; ++i)
            offered += offer_stones.itemAt(i) ? offer_stones.itemAt(i).implicitWidth / wall.unit : 0;
        const least_offered = wall.offers_open ? Math.min(offered, 620) : 0;
        let level = 0;
        while (level < wall.men_at.length - 1 && wall.measure(level) + least_offered > room)
            level += 1;
        const fixed = wall.measure(level);
        const shrink = Math.max(0.6, Math.min(1, room / (fixed + least_offered)));
        wall.fold = level;
        if (Math.abs(shrink - wall.shrink) > 0.02 || shrink === 1)
            wall.shrink = shrink;
        wall.lay_pages(room / wall.shrink - fixed, offered);
    }

    function lay_pages(room, offered) {
        const starts = [0];
        if (wall.offers_open && offered > room) {
            let used = 0;
            for (let i = 0; i < offer_stones.count; ++i) {
                const width = offer_stones.itemAt(i) ? offer_stones.itemAt(i).implicitWidth / wall.unit : 0;
                if (used > 0 && used + width > room - more_stone.implicitWidth / wall.unit) {
                    starts.push(i);
                    used = 0;
                }
                used += width;
            }
        }
        if (starts.join() !== wall.page_starts.join())
            wall.page_starts = starts;
        if (wall.page >= starts.length)
            wall.page = 0;
    }

    function relay() {
        Qt.callLater(wall.lay_stones);
    }

    property var page_starts: [0]
    property int page: 0
    readonly property int page_from: page_starts[Math.min(page, page_starts.length - 1)] || 0
    readonly property int page_to: page + 1 < page_starts.length ? page_starts[page + 1] : offer_keys.length

    // A stone stays the same item for as long as the same thing is offered on it, so a
    // held click survives the polls that bring its numbers up to date.
    property var offer_keys: []
    property var order_ids: []

    function follow_offers() {
        const keys = offer_book.offers.map(offer => offer.key);
        if (keys.join() !== wall.offer_keys.join()) {
            wall.page = 0;
            wall.offer_keys = keys;
        }
    }

    function follow_orders() {
        const own = wall.has_movable_units ? book.primaryCommands : [];
        const ids = own.concat(book.contextualCommands).map(entry => entry.id).filter(id => !wall.choosing_site || id === "build");
        if (ids.join() !== wall.order_ids.join())
            wall.order_ids = ids;
    }

    onWidthChanged: relay()
    onNatural_unitChanged: relay()
    onChoosing_siteChanged: follow_orders()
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

        function width_at(level) {
            return shown_at(level) ? Math.max(words_width / unit + 24, least_width_of(wall.men_at[level])) : 0;
        }

        unit: wall.unit
        nation: wall.nation
        most_width: 170
        most_men: wall.men_at[wall.fold]
        visible: shown_at(wall.fold)
        onWords_widthChanged: wall.relay()
        onShownChanged: wall.relay()
        tooltip.summary: tooltip.visible ? report.group_summary(group) : ""
        tooltip.details: tooltip.visible ? report.group_facts(group) : []
        tooltip.status: qsTr("Double-click to look at them. Right-click to read what they are for.")
    }

    // A word of the small line of the map stone that can be clicked.
    component Word: Text {
        id: word

        property string about: ""
        property bool chosen: false

        signal taken

        color: WallStyle.ink(wall.nation)
        font.family: Design.Typography.family
        font.pixelSize: Math.max(14, Math.round(20 * wall.unit))
        font.bold: true
        font.underline: word_pointer.containsMouse || activeFocus || chosen
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.description: about
        Accessible.onPressAction: word.taken()
        Keys.onSpacePressed: word.taken()
        Keys.onReturnPressed: word.taken()

        MouseArea {
            id: word_pointer

            anchors.fill: parent
            anchors.margins: -7 * wall.unit
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                Design.UiSound.activate();
                word.taken();
            }
        }

        Design.IronTooltip {
            // Clear of the wall, whose words it would cover.
            y: -height - word.mapToItem(wall, 0, 0).y + wall.height - (WallStyle.stone_height + 8) * wall.unit
            visible: word_pointer.containsMouse && word.about !== ""
            text: word.about
        }
    }

    Row {
        id: row

        anchors.left: parent.left
        anchors.bottom: parent.bottom
        height: Math.round(WallStyle.stone_height * wall.unit)

        Stone {
            id: map_stone

            readonly property bool has_target: wall.facts.missionStaged && game.mission.active_has_target

            objectName: "mapStone"
            pattern: 0
            implicitWidth: Math.round((WallStyle.map_side + 12) * wall.unit)
            rise: 0
            sentence: true
            words: [wall.facts.primaryObjectiveText, wall.facts.objectiveCompactText].filter(part => part !== "").join("  ")
            live: wall.facts.objectivesAvailable
            about: wall.facts.objective_tooltip(has_target)
            tooltip.summary: about
            tooltip.status: qsTr("Right-click for every objective and defeat condition") + " (O)"
            pointed_out: false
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

            Row {
                parent: map_stone
                anchors.horizontalCenter: parent.horizontalCenter
                y: Math.round((map_stone.words === "" ? 65 : 85) * wall.unit - height / 2)
                spacing: 24 * wall.unit

                Word {
                    objectName: "pauseWord"
                    text: wall.game_is_paused ? qsTr("Resume") : qsTr("Pause")
                    chosen: wall.game_is_paused
                    about: (wall.game_is_paused ? qsTr("Resume (%1)") : qsTr("Pause (%1)")).arg(InputBindings.display_shortcut_for("rts.pause"))
                    onTaken: wall.pause_toggled()
                }

                Word {
                    objectName: "speedWord"
                    visible: !wall.speed_locked
                    text: qsTr("Speed %1").arg(GameSpeeds.label(wall.current_speed))
                    about: qsTr("Click for the next speed.") + "\n" + qsTr("Speed up %1, slow down %2").arg(InputBindings.display_shortcut_for("rts.speed_up")).arg(InputBindings.display_shortcut_for("rts.speed_down"))
                    onTaken: {
                        const all = GameSpeeds.options;
                        wall.speed_changed(all[(GameSpeeds.index_of(wall.current_speed) + 1) % all.length]);
                    }
                }

                Word {
                    objectName: "moreWord"
                    text: wall.more_open ? qsTr("Back") : qsTr("More")
                    chosen: wall.more_open
                    about: qsTr("Objectives, camera, and the field manual")
                    onTaken: wall.more_open = !wall.more_open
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
                chosen: false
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
                least_width: 86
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
            least_width: 94
            goes_at: wall.stores_needed ? 4 : 2
            shown: !wall.facts.convoyEscort && !wall.more_open
            words: String(wall.facts.manpower())
            small_words: qsTr("of %1").arg(wall.facts.manpower_cap())
            about: wall.facts.manpower_tooltip()
            tooltip.title: qsTr("Manpower")
            tooltip.summary: about
            tooltip.details: tooltip.visible && wall.ready ? [report.fact(qsTr("Players"), wall.facts.owners_tooltip()), report.fact(qsTr("Enemies defeated"), game.enemy_troops_defeated)] : []
            tooltip.status: qsTr("Next production building (%1). Queue troops or trade without moving the camera; hold Shift with the key to look at it.").arg(InputBindings.display_shortcut_for("rts.cycle_production_building"))
            onTaken: wall.facts.cycle_production_building(false)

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
            least_width: 94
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

        // The one thing that is looked at: a house of ours, or somebody else.
        Stone {
            id: looked_at

            readonly property var info: wall.inspecting ? wall.inspected : ({})
            readonly property string kind: info.typeKey || ""
            readonly property var farm: offer_book.farm
            readonly property bool own: info.isOwn === true

            objectName: "inspectedStone"
            pattern: 1
            least_width: 150
            shown: wall.inspecting && info.isBuilding === true && !wall.more_open
            words: info.name || ""
            small_words: {
                if (own && offer_book.barracks.has_barracks)
                    return qsTr("Reserve %1 / %2").arg(offer_book.barracks.manpower_available || 0).arg(offer_book.barracks.max_units || 0);
                if (own && offer_book.temple.has_temple)
                    return qsTr("Reserve %1 / %2").arg(offer_book.temple.manpower_available || 0).arg(offer_book.temple.max_units || 0);
                if (own && farm.has_farm)
                    return farm.ripe ? qsTr("Ripe") : qsTr("%1% grown").arg(Math.round((farm.growth || 0) * 100));
                return own ? report.percent(info.healthRatio) : report.side_of(info) + " · " + report.percent(info.healthRatio);
            }
            about: wall.inspecting ? report.inspected_summary(info) : ""
            tooltip.summary: about
            tooltip.details: tooltip.visible ? report.inspected_facts(info) : []
            tooltip.status: info.allyCall === "attack" ? qsTr("Click to ask your allies to attack it.") : info.allyCall === "defend" && kind !== "barracks" ? qsTr("Click to ask your allies to defend it.") : ""
            onTaken: {
                if (info.allyCall)
                    game.production.call_allies(info.id);
            }

            Miniature {
                x: -width / 2
                y: below_feet - height
                unit: wall.unit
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

        // --- The orders: each is a man who does it
        Repeater {
            model: wall.order_ids

            delegate: Stone {
                id: order

                required property string modelData
                required property int index
                readonly property var entry: book.command_by_id(modelData)

                function width_at(level) {
                    return shown_at(level) ? length_with(wall.short_words_at(level) ? face.short_label : face.label) : 0;
                }

                implicitWidth: Math.round(length_with(words) * unit)

                readonly property var face: (book.action_states, book.current_command_mode, book.face_of(entry))

                objectName: "order_" + modelData
                most_width: 150
                pattern: index + 2
                least_width: 100
                shown: !wall.more_open
                words: wall.short_words_at(wall.fold) ? face.short_label : face.label
                small_words: face.placing ? (modelData === "build" ? qsTr("Choose one") : qsTr("Pick a target")) : face.status !== "" ? face.status : face.coverage !== "" ? face.coverage : face.hotkey
                possible: !face.blocked
                chosen: face.active || face.placing
                pointed_out: book.tutorial_spotlights(modelData)
                about: possible ? entry.hint || "" : face.reason
                tooltip.title: face.label
                tooltip.hotkey: face.hotkey
                tooltip.summary: entry.hint || ""
                tooltip.details: tooltip.visible ? face.details : []
                tooltip.warning: possible ? "" : face.reason
                onTaken: {
                    Design.UiSound.activate();
                    book.invoke_command(entry);
                }
                onRefused: {
                    Design.UiSound.warning();
                    book.refuse(face.reason);
                }

                Miniature {
                    x: -width / 2
                    y: below_feet - height
                    unit: wall.unit
                    picture: "orders/" + order.modelData
                    nation: wall.nation
                    painted: order.face.cooldown > 0 ? 1 - order.face.cooldown : order.possible || order.face.passive ? 1 : 0
                    otherwise: Design.Icons.command(order.modelData)
                }
            }
        }

        // --- What the selected house or crew can make
        Repeater {
            id: offer_stones

            model: wall.offer_keys

            delegate: Stone {
                id: offer_stone

                required property string modelData
                required property int index
                readonly property var offer: offer_book.offers[index] || ({})
                readonly property bool making: offer.making >= 0

                function width_at(level) {
                    return 0;
                }

                objectName: "offer_" + modelData
                pattern: index
                least_width: offer.group === "buildings" ? 128 : 100
                most_width: 150
                shown: wall.offers_open && index >= wall.page_from && index < wall.page_to
                words: offer.label || ""
                small_words: offer.note || offer.hotkey || ""
                costs: offer.note ? [] : offer.costs || []
                possible: offer.enabled === true || offer.repeating === true
                chosen: offer.chosen === true || offer.repeating === true || (offer.site === true && wall.placement !== null && wall.placement.is_placing_construction === true && wall.placement.pending_builder_construction_type === offer.key)
                pointed_out: book.tutorialFocusRegion === "production" && !!offer.slot && possible
                about: possible ? offer.tooltip || "" : offer.reason || ""
                tooltip.hotkey: offer.hotkey || ""
                tooltip.summary: (offer.repeating ? qsTr("Recruiting on repeat. Ctrl-click to stop.") + "\n" : "") + (offer.tooltip || "")
                tooltip.warning: possible ? "" : offer.reason || ""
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

                Miniature {
                    x: -width / 2
                    y: below_feet - height
                    unit: wall.unit
                    picture: offer_stone.offer.picture ? offer_stone.offer.group + "/" + offer_stone.offer.picture + (offer_stone.offer.pieces ? "_" + offer_stone.offer.pieces : "") : ""
                    nation: offer_stone.offer.nation || wall.nation
                    painted: offer_stone.making ? offer_stone.offer.making : offer_stone.possible || offer_stone.offer.done ? 1 : 0
                    otherwise: Design.Icons.unit(offer_stone.offer.picture || "", offer_stone.offer.nation || "")
                }

                // How many more of them wait their turn.
                Text {
                    x: 26 * wall.unit
                    y: -78 * wall.unit
                    visible: (offer_stone.offer.waiting || 0) > 0
                    text: "+" + offer_stone.offer.waiting
                    color: "#fbf1dc"
                    style: Text.Outline
                    styleColor: WallStyle.ink(wall.nation)
                    font.family: Design.Typography.family
                    font.pixelSize: Math.round(25 * wall.unit)
                    font.bold: true
                }
            }
        }

        Stone {
            id: more_stone

            readonly property int hidden_offers: wall.offer_keys.length - (wall.page_to - wall.page_from)

            function width_at(level) {
                return 0;
            }

            objectName: "moreOffers"
            pattern: 3
            least_width: 110
            rise: 0
            shown: wall.offers_open && wall.page_starts.length > 1
            words: qsTr("%1 more").arg(hidden_offers)
            small_words: ""
            onTaken: {
                Design.UiSound.activate();
                wall.page = (wall.page + 1) % wall.page_starts.length;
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

    // The wall ends in two broken courses.
    Repeater {
        model: 2

        delegate: Item {
            required property int index

            anchors.bottom: parent.bottom
            anchors.left: row.right
            anchors.leftMargin: index * 48 * wall.unit
            width: (index === 0 ? 48 : 26) * wall.unit
            height: (index === 0 ? 72 : 44) * wall.unit
            clip: true

            Image {
                width: parent.width
                height: Math.round(WallStyle.stone_height * wall.unit)
                source: WallStyle.stone(wall.nation, parent.index + 1)
                sourceClipRect: Qt.rect(parent.index === 0 ? 0 : 440 - 100, 0, 100, 220)
                mipmap: true
            }
        }
    }

    MinimapView {
        id: map

        objectName: "minimap"
        x: 6 * wall.unit
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.round((WallStyle.stone_height - WallStyle.feet) * wall.unit)
        width: Math.round(WallStyle.map_side * wall.unit)
        height: width
        accessibleName: qsTr("Minimap")
        tip: qsTr("Left click moves the camera, right click orders selected troops.\nVisible: currently scouted, enemies shown.\nExplored: seen before, terrain only.\nUnseen: never scouted.")
        minimap: wall.ready ? game.minimap : null
        waveAlerts: wall.ready && game.waves ? game.waves.alerts : []
        currentTask: wall.watch_target
        tutorialPins: book.tutorial && book.tutorial.active ? book.tutorial.focus_points : []
        taskPins: wall.facts.task_pins

        Design.IronSpotlight {
            active: book.tutorialFocusRegion === "minimap"
        }
    }

    // What an order still needs, or why it was refused: one line over the wall.
    Lime {
        id: word_line

        objectName: "wallLine"
        readonly property bool wants_target: wall.current_command_mode !== "normal"
        readonly property bool wants_site: wall.placement !== null && wall.placement.is_placing_construction === true
        readonly property string asks: wants_site ? book.placing_text(wall.placement.pending_builder_construction_type || wall.placement.pending_building_type || "") : wants_target ? book.command_banner_text() : ""

        x: Math.max(map.x + map.width + 24 * wall.unit, Math.min(row.width - width, wall.width - width - 24 * wall.unit))
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.round((WallStyle.stone_height + (wall.offers_open && wall.crew_selected ? WallStyle.building_rise : WallStyle.rise - 14)) * wall.unit)
        visible: text !== ""
        text: book.recent_order_text !== "" ? book.recent_order_text : asks !== "" ? asks + "  ·  " + qsTr("Right-click to cancel") : ""
        refused: book.recent_order_text !== "" && !book.recent_order_accepted
        font.pixelSize: Math.max(15, Math.round(25 * wall.unit))
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }
}
