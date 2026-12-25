import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Core 1.0
import StandardOfIron.Design 1.0 as Design

// The orders that can be given to the selected troops: which there are, what each one
// needs, whether it can be given now, and how it is given. It draws nothing.
Item {
    id: book

    property string current_command_mode: "normal"
    property int selection_tick
    property bool has_movable_units
    property var action_states: ({})
    property var selection_groups: []
    property int selection_count: 0
    property string recent_order_text: ""
    property bool recent_order_accepted: true

    signal command_mode_changed(string mode)

    function game_ready() {
        return typeof game !== 'undefined' && game !== null;
    }

    function update_action_states() {
        action_states = (game_ready() && game.orders.action_states) ? game.orders.action_states() : ({});
    }

    function refresh_selection() {
        var model = game_ready() ? game.selected_units_model : null;
        if (!model) {
            selection_groups = [];
            selection_count = 0;
            return;
        }
        selection_groups = model.grouped_by_type ? model.grouped_by_type() : [];
        selection_count = model.rowCount();
    }

    function action_state(actionId) {
        var state = action_states ? action_states[actionId] : null;
        return state || {
            "enabled": false,
            "active": false,
            "mixed": false,
            "placing": false,
            "passive": false,
            "eligibleCount": 0,
            "activeCount": 0,
            "readyCount": 0,
            "detail": ({})
        };
    }

    function detail_of(state) {
        return state && state.detail ? state.detail : ({});
    }

    function measure(value) {
        return qsTr("%1 m").arg(Math.round(value));
    }

    function seconds(value) {
        return qsTr("%1s").arg(Math.max(0, Math.ceil(value)));
    }

    function fact(term, text) {
        return {
            "term": term,
            "text": text
        };
    }

    function command_details(entry, state) {
        var d = book.detail_of(state);
        switch (entry.id) {
        case "guard":
            return [book.fact(qsTr("Give it"), qsTr("Press Guard, then click the ground to hold. Right-click cancels.")), book.fact(qsTr("Reach"), qsTr("Most guards pursue enemies within %1 of the post, then return.").arg(book.measure(d.radius !== undefined ? d.radius : 10))), book.fact(qsTr("Formation"), qsTr("Roman swordsmen form a Testudo against arrows from all sides. Carthaginian swordsmen form a Shield Wall against frontal attacks. Protection starts when shields lock.")), book.fact(qsTr("Release"), qsTr("Press Guard again or attack. A move releases troops outside shield formations.")), book.fact(qsTr("Troops"), qsTr("Any soldier, and the commander.")), book.fact(qsTr("vs Hold"), qsTr("Hold keeps archers and spearmen in place."))];
        case "hold":
            return [book.fact(qsTr("Give it"), qsTr("Press Hold. There is nothing to click.")), book.fact(qsTr("Stance"), qsTr("They kneel, strike whatever reaches them, and never pursue.")), book.fact(qsTr("Dug in"), qsTr("Archers reach %1% further and spearmen %2%; both hit %3% harder, take %4% more punishment, and braced spears break a charge.").arg(d.archerRangeBonusPercent !== undefined ? d.archerRangeBonusPercent : 50).arg(d.spearmanRangeBonusPercent !== undefined ? d.spearmanRangeBonusPercent : 100).arg(d.damageBonusPercent !== undefined ? d.damageBonusPercent : 50).arg(d.healthBonusPercent !== undefined ? d.healthBonusPercent : 20)), book.fact(qsTr("Release"), qsTr("Press Hold again, or order a move, attack or Stop. Standing up takes a moment.")), book.fact(qsTr("Troops"), qsTr("Archers and spearmen only.")), book.fact(qsTr("vs Guard"), qsTr("Guard would chase; Hold trades that for reach and staying power."))];
        case "patrol":
            return [book.fact(qsTr("Give it"), qsTr("Press Patrol, left-click the first waypoint, then left-click the second. Right-click cancels.")), book.fact(qsTr("Route"), qsTr("They march between the two points for good, attacking whatever crosses the line.")), book.fact(qsTr("Release"), qsTr("Any other order, or Stop, clears the route.")), book.fact(qsTr("Troops"), qsTr("Every soldier and the commander."))];
        case "aura":
            return [book.fact(qsTr("Effect"), d.summary !== undefined && d.summary !== "" ? d.summary : qsTr("Nearby troops fight with steadier morale and the commander's own bonus.")), book.fact(qsTr("Reach"), qsTr("%1 around the commander, and it moves with him.").arg(book.measure(d.radius !== undefined ? d.radius : 12))), book.fact(qsTr("Lasts"), book.seconds(d.duration !== undefined ? d.duration : 15)), book.fact(qsTr("Recharge"), qsTr("%1 once it fades. A wounded commander cannot call it.").arg(book.seconds(d.cooldown !== undefined ? d.cooldown : 60))), book.fact(qsTr("Troops"), qsTr("Your own living troops inside the ring; a glow marks each one."))];
        }
        return entry.details || [];
    }

    function turn_keys() {
        return InputBindings.display_shortcut_for("rts.build_rotate_left") + " " + InputBindings.display_shortcut_for("rts.build_rotate_right");
    }

    // How the chosen building is put on the ground.
    function placing_text(item) {
        switch (item) {
        case "wall_segment":
            return qsTr("Drag to draw the wall, turning to round a corner. Wheel or %1 swaps the corner. Hold Shift to keep drawing.").arg(book.turn_keys());
        case "wall_gate":
            return qsTr("Click a straight wall to insert a gate, or click open ground to build one. Wheel or %1 turns it. Hold Shift to place more.").arg(book.turn_keys());
        case "defense_tower":
            return qsTr("Click a completed wall to insert a tower, or click open ground to build one.");
        case "wall_ladder":
            return qsTr("Click behind your wall to lean a ladder on it. Hold Shift to place more.");
        case "collect":
        case "cut_tree":
        case "collect_stone":
        case "collect_iron_ore":
        case "harvest_grain":
        case "slaughter_sheep":
            return qsTr("Left-click what the builders should work.");
        default:
            return qsTr("Left-click to place. Wheel or %1 turns it. Hold Shift to place more.").arg(book.turn_keys());
        }
    }

    readonly property var gatherPriorities: ["", "cut_tree", "collect_stone", "collect_iron_ore", "harvest_grain"]
    readonly property var tutorial: (typeof game !== 'undefined' && game && game.tutorial) ? game.tutorial : null
    readonly property var tutorialFocusActions: (book.tutorial && book.tutorial.active) ? book.tutorial.focus_actions : []
    readonly property string tutorialFocusRegion: (book.tutorial && book.tutorial.active) ? book.tutorial.focus_region : ""

    function tutorial_spotlights(actionId) {
        return book.tutorialFocusActions.indexOf(actionId) >= 0;
    }

    function gather_priority_short(priority) {
        if (priority === "cut_tree")
            return qsTr("Wood");
        if (priority === "collect_stone")
            return qsTr("Stone");
        if (priority === "collect_iron_ore")
            return qsTr("Iron");
        if (priority === "harvest_grain")
            return qsTr("Food");
        return qsTr("Any");
    }

    function gather_priority_label(priority) {
        if (priority === "cut_tree")
            return qsTr("Wood only");
        if (priority === "collect_stone")
            return qsTr("Stone only");
        if (priority === "collect_iron_ore")
            return qsTr("Iron only");
        if (priority === "harvest_grain")
            return qsTr("Food first");
        return qsTr("Any resource");
    }

    function advance_auto_gather(state) {
        if (!book.game_ready() || !game.activity)
            return;
        var current = book.detail_of(state).priority || "";
        if (!state.active) {
            game.activity.set_auto_gather(true, book.gatherPriorities[0]);
            return;
        }
        var next = book.gatherPriorities.indexOf(current) + 1;
        if (next >= book.gatherPriorities.length) {
            game.activity.set_auto_gather(false);
            return;
        }
        game.activity.set_auto_gather(true, book.gatherPriorities[next]);
    }

    function command_status(entry, state) {
        var d = book.detail_of(state);
        if (entry.id === "patrol") {
            if (d.waypointStage === 1)
                return qsTr("Click waypoint 1");
            if (d.waypointStage === 2)
                return qsTr("Click waypoint 2");
            if (state.active)
                return qsTr("On patrol");
            return "";
        }
        if (entry.id === "aura") {
            if (state.active)
                return qsTr("Active %1").arg(book.seconds(d.remaining !== undefined ? d.remaining : 0));
            if (d.cooldownRemaining !== undefined && d.cooldownRemaining > 0)
                return qsTr("Ready in %1").arg(book.seconds(d.cooldownRemaining));
            if (state.enabled)
                return qsTr("Ready");
            return "";
        }
        if (entry.id === "auto_gather" && state.active)
            return book.gather_priority_label(d.priority || "");
        if (entry.id === "guard" && state.active)
            return qsTr("Holding a spot");
        if (entry.id === "hold" && state.active)
            return qsTr("Dug in");
        return "";
    }

    function command_cooldown(entry, state) {
        if (entry.id !== "aura")
            return 0;
        var d = book.detail_of(state);
        if (!d.cooldown || d.cooldown <= 0 || !d.cooldownRemaining)
            return 0;
        return Math.max(0, Math.min(1, d.cooldownRemaining / d.cooldown));
    }

    function aura_is_ticking() {
        var d = book.detail_of(book.action_state("aura"));
        return (d.remaining !== undefined && d.remaining > 0) || (d.cooldownRemaining !== undefined && d.cooldownRemaining > 0);
    }

    function unavailable_reason(entry, state) {
        if (state.passive && entry.passiveReason)
            return entry.passiveReason;
        if (entry.needsTroops && !has_movable_units)
            return qsTr("Select troops first");
        return entry.unavailable;
    }

    // Orders that were taken show in the field; the wall speaks up when one is refused.
    function refuse(reason) {
        book.recent_order_accepted = false;
        book.recent_order_text = reason;
        recentOrderClear.interval = 4200;
        recentOrderClear.restart();
    }

    function say(words) {
        book.recent_order_accepted = true;
        book.recent_order_text = words;
        recentOrderClear.interval = 2200;
        recentOrderClear.restart();
    }

    function command_banner_text() {
        if (!book.recent_order_accepted && book.recent_order_text !== "")
            return book.recent_order_text;
        if (!has_movable_units)
            return qsTr("No troops selected");
        if (current_command_mode === "normal")
            return book.recent_order_text !== "" ? book.recent_order_text : qsTr("Orders ready");
        if (current_command_mode === "patrol") {
            var stage = book.detail_of(book.action_state("patrol")).waypointStage;
            if (stage === 2)
                return qsTr("Patrol: click the second waypoint");
            return qsTr("Patrol: click the first waypoint");
        }
        if (current_command_mode === "guard")
            return qsTr("Guard: click the spot to hold");
        var labels = ({
                "attack": qsTr("Attack order"),
                "heal": qsTr("Medic order"),
                "build": qsTr("Engineer order"),
                "repair": qsTr("Repair order"),
                "dismantle": qsTr("Dismantle order"),
                "collect": qsTr("Collection order"),
                "deliver": qsTr("Barracks delivery"),
                "formation": qsTr("Formation order"),
                "rally": qsTr("Rally order")
            });
        return labels[current_command_mode] || qsTr("Stop command");
    }

    readonly property var commands: [{
            "id": "attack",
            "label": qsTr("Attack"),
            "binding": "rts.order_attack",
            "needsTroops": true,
            "mode": "attack",
            "hint": qsTr("Send the selected troops at one enemy unit or building."),
            "details": [{
                    "term": qsTr("Give it"),
                    "text": qsTr("Press Attack, then left-click the target. Right-click cancels. A right-click on an enemy does the same thing.")
                }, {
                    "term": qsTr("Scope"),
                    "text": qsTr("They chase the target until it dies or you order otherwise.")
                }, {
                    "term": qsTr("Troops"),
                    "text": qsTr("Every fighting unit; healers and builders sit it out.")
                }],
            "unavailable": qsTr("Attack is not available for the current selection")
        }, {
            "id": "guard",
            "label": qsTr("Guard"),
            "binding": "rts.order_guard",
            "needsTroops": true,
            "mode": "guard",
            "hint": qsTr("Hold a spot. Roman and Carthaginian swordsmen raise shields. They can still march, but move slower and deal less melee damage."),
            "unavailable": qsTr("Guard is not available for the current selection"),
            "invoke": function () {
                var state = book.action_state("guard");
                if (state.active && !state.placing && book.game_ready())
                    game.orders.guard();
                book.command_mode_changed(state.active || state.placing ? "normal" : "guard");
            }
        }, {
            "id": "patrol",
            "label": qsTr("Patrol"),
            "binding": "rts.order_patrol",
            "needsTroops": true,
            "mode": "patrol",
            "hint": qsTr("March a beat between two points and fight whatever crosses it."),
            "unavailable": qsTr("Patrol is not available for the current selection")
        }, {
            "id": "heal",
            "label": qsTr("Medic"),
            "needsTroops": true,
            "hint": qsTr("Healers tend nearby allies. Keep them protected from melee."),
            "details": [{
                    "term": qsTr("Passive"),
                    "text": qsTr("Healers automatically mend other nearby allies. Healing received by another healer is reduced.")
                }, {
                    "term": qsTr("Troops"),
                    "text": qsTr("Healers only. Keep them behind the line and they will work.")
                }],
            "passiveReason": qsTr("Healers automatically heal nearby allies. This is passive, not a manual order."),
            "unavailable": qsTr("Select healer units")
        }, {
            "id": "stop",
            "label": qsTr("Stop"),
            "binding": "rts.order_stop",
            "needsTroops": true,
            "ignoreActionState": true,
            "hint": qsTr("Drop everything the selected troops are doing and stand still."),
            "details": [{
                    "term": qsTr("Clears"),
                    "text": qsTr("Movement, the current target, Patrol, Hold, formation and gathering orders.")
                }, {
                    "term": qsTr("Keeps"),
                    "text": qsTr("Guard: press Guard again to release troops from their anchor.")
                }],
            "unavailable": qsTr("Select troops first"),
            "invoke": function () {
                if (book.game_ready() && game.orders.stop)
                    game.orders.stop();
            }
        }, {
            "id": "hold",
            "label": qsTr("Hold"),
            "binding": "rts.order_hold",
            "needsTroops": true,
            "hint": qsTr("Stand fast. Troops dig in where they are, hit harder and further, and never pursue."),
            "unavailable": qsTr("Hold is only available to archers and spearmen"),
            "invoke": function () {
                if (book.game_ready() && game.orders.hold)
                    game.orders.hold();
            }
        }, {
            "id": "build",
            "label": qsTr("Build"),
            "binding": "rts.order_build",
            "needsTroops": true,
            "mode": "build",
            "hint": qsTr("Open the builder's structure list and place one."),
            "details": [{
                    "term": qsTr("Give it"),
                    "text": qsTr("Pick a structure, move the outline onto flat clear ground, scroll or press [ and ] to rotate, left-click to confirm. Right-click cancels.")
                }, {
                    "term": qsTr("Troops"),
                    "text": qsTr("Builders only.")
                }],
            "unavailable": qsTr("Build is only available to builders"),
            "invoke": function () {
                if (!book.game_ready())
                    return;
                if (game.placement.is_placing_construction && game.placement.on_construction_cancel) {
                    game.placement.on_construction_cancel();
                    return;
                }
                if (book.current_command_mode === "build") {
                    book.command_mode_changed("normal");
                    return;
                }
                if (game.orders.build)
                    game.orders.build();
            }
        }, {
            "id": "collect",
            "label": qsTr("Collect"),
            "binding": "rts.order_collect",
            "needsTroops": true,
            "activeFromPlacing": true,
            "hint": qsTr("Send a builder to fell a tree, break a boulder, work an ore seam, reap a ripe farm or slaughter a sheep."),
            "details": [{
                    "term": qsTr("Give it"),
                    "text": qsTr("Press Collect, then left-click the node. Right-click cancels.")
                }, {
                    "term": qsTr("Scope"),
                    "text": qsTr("The load only counts once it is dropped at the yard beside a barracks.")
                }, {
                    "term": qsTr("Troops"),
                    "text": qsTr("Builders only.")
                }],
            "unavailable": qsTr("Collect is only available to builders"),
            "invoke": function () {
                if (!book.game_ready())
                    return;
                if (book.action_state("collect").placing) {
                    if (game.placement.on_construction_cancel)
                        game.placement.on_construction_cancel();
                    book.command_mode_changed("normal");
                    return;
                }
                if (game.placement.start_builder_construction)
                    game.placement.start_builder_construction("collect");
            }
        }, {
            "id": "auto_gather",
            "label": qsTr("Auto Gather"),
            "shortLabel": qsTr("Auto"),
            "binding": "rts.order_auto_gather",
            "needsTroops": true,
            "hint": qsTr("Builders keep finding and working the nearest resource on their own."),
            "details": [{
                    "term": qsTr("Scope"),
                    "text": qsTr("Runs until you stop it; any new order cancels it.")
                }, {
                    "term": qsTr("Pick a resource"),
                    "text": qsTr("Press again to cycle any resource, wood, stone, iron, food, then off.")
                }, {
                    "term": qsTr("Troops"),
                    "text": qsTr("Builders only.")
                }],
            "unavailable": qsTr("Auto Gather is only available to builders"),
            "invoke": function () {
                book.advance_auto_gather(book.action_state("auto_gather"));
                book.update_action_states();
            }
        }, {
            "id": "repair",
            "label": qsTr("Repair"),
            "binding": "rts.order_repair",
            "needsTroops": true,
            "activeFromPlacing": true,
            "hint": qsTr("Send a builder to mend one of your damaged buildings."),
            "details": [{
                    "term": qsTr("Give it"),
                    "text": qsTr("Press Repair, then left-click the damaged building. Right-click cancels.")
                }, {
                    "term": qsTr("Troops"),
                    "text": qsTr("Builders only.")
                }],
            "unavailable": qsTr("Repair is only available to builders"),
            "invoke": function () {
                if (book.game_ready() && game.activity)
                    game.activity.begin_repair_order();
            }
        }, {
            "id": "dismantle",
            "label": qsTr("Dismantle"),
            "shortLabel": qsTr("Scrap"),
            "binding": "rts.order_dismantle",
            "needsTroops": true,
            "activeFromPlacing": true,
            "hint": qsTr("Send builders to take one of your own buildings apart and get part of its cost back."),
            "details": [{
                    "term": qsTr("Give it"),
                    "text": qsTr("Press Dismantle, then left-click your building. Right-click cancels.")
                }, {
                    "term": qsTr("Pays back"),
                    "text": qsTr("Part of what it cost, once the work finishes. Calling the crew off pays nothing.")
                }, {
                    "term": qsTr("Crew"),
                    "text": qsTr("Builders only; up to three of them speed it up.")
                }],
            "unavailable": qsTr("Dismantle is only available to builders"),
            "invoke": function () {
                if (book.game_ready() && game.activity)
                    game.activity.begin_dismantle_order();
            }
        }, {
            "id": "divide",
            "label": qsTr("Split"),
            "binding": "rts.order_divide",
            "needsTroops": true,
            "hint": qsTr("Break the selected squad into two smaller ones so they can work or fight in two places at once."),
            "details": [{
                    "term": qsTr("Each half"),
                    "text": qsTr("Carries half the men, half the health and does its work at half the speed.")
                }, {
                    "term": qsTr("Needs"),
                    "text": qsTr("A squad of at least four still standing.")
                }],
            "unavailable": qsTr("This squad is too small to divide"),
            "invoke": function () {
                if (book.game_ready() && game.activity)
                    game.activity.divide_selected_squads();
            }
        }, {
            "id": "join",
            "label": qsTr("Join"),
            "binding": "rts.order_join",
            "needsTroops": true,
            "hint": qsTr("Fold squads of the same kind that have lost men back into full-strength ones."),
            "details": [{
                    "term": qsTr("Needs"),
                    "text": qsTr("Squads of the same kind standing close together, at least one of them short of men.")
                }, {
                    "term": qsTr("Result"),
                    "text": qsTr("Their men fill whole squads first and any left over stay together as one smaller squad. No man is lost.")
                }],
            "unavailable": qsTr("Select squads of the same kind that have lost men"),
            "invoke": function () {
                if (book.game_ready() && game.activity)
                    game.activity.merge_selected_squads();
            }
        }, {
            "id": "deliver",
            "label": qsTr("Deliver"),
            "needsTroops": true,
            "mode": "deliver",
            "hint": qsTr("Send civilians to a barracks to refill the reserve it recruits from."),
            "details": [{
                    "term": qsTr("Give it"),
                    "text": qsTr("Press Deliver, then left-click a friendly barracks. Right-click cancels.")
                }, {
                    "term": qsTr("Troops"),
                    "text": qsTr("Civilians only; other selected units ignore it.")
                }],
            "unavailable": qsTr("Deliver is only available to civilians")
        }, {
            "id": "rally",
            "label": qsTr("Rally"),
            "binding": "rts.commander_rally",
            "hint": qsTr("The commander plants a flag and the army marches to it."),
            "details": [{
                    "term": qsTr("Give it"),
                    "text": qsTr("Press Rally, then left-click where the flag should stand. He walks there and plants it.")
                }, {
                    "term": qsTr("Scope"),
                    "text": qsTr("Troops near the flag march in; it also steadies wavering men.")
                }, {
                    "term": qsTr("Troops"),
                    "text": qsTr("Needs your commander selected.")
                }],
            "unavailable": qsTr("Select a commander to use rally"),
            "invoke": function () {
                if (book.game_ready() && game.commander.start_flag_rally)
                    game.commander.start_flag_rally();
            }
        }, {
            "id": "gate",
            "label": qsTr("Gate"),
            "hint": qsTr("Cycle the selected gates: automatic, held open, held shut."),
            "details": [{
                    "term": qsTr("Scope"),
                    "text": qsTr("Automatic gates open for your own troops and shut behind them.")
                }, {
                    "term": qsTr("Troops"),
                    "text": qsTr("Select one of your own gates.")
                }],
            "unavailable": qsTr("Select one of your gates to control it"),
            "invoke": function () {
                if (book.game_ready() && game.orders.gate) {
                    game.orders.gate();
                    book.update_action_states();
                }
            }
        }, {
            "id": "roll_stones",
            "label": qsTr("Roll Stones"),
            "shortLabel": qsTr("Stones"),
            "hint": qsTr("The men beside the stone cache heave it over the edge. The boulders crash down the slope and crush whatever is climbing it."),
            "details": [{
                    "term": qsTr("Give it"),
                    "text": qsTr("Stand troops next to stones your side holds at the top of a hill path, then press Roll Stones when the enemy climbs.")
                }, {
                    "term": qsTr("Scope"),
                    "text": qsTr("The stones roll down the path below the cache. Each cache can be used once.")
                }, {
                    "term": qsTr("Troops"),
                    "text": qsTr("The first troops to reach a cache claim it for their side.")
                }],
            "unavailable": qsTr("Move troops next to stones your side holds"),
            "invoke": function () {
                if (book.game_ready() && game.orders.roll_stones) {
                    game.orders.roll_stones();
                    book.update_action_states();
                }
            }
        }, {
            "id": "cross_raft",
            "label": qsTr("Cross by Raft"),
            "shortLabel": qsTr("Raft"),
            "hint": qsTr("The selected troops line up at the river raft and are ferried to the far bank, one unit per trip."),
            "details": [{
                    "term": qsTr("Give it"),
                    "text": qsTr("Bring troops near either bank of a raft crossing, then press Cross by Raft.")
                }, {
                    "term": qsTr("Scope"),
                    "text": qsTr("The raft carries one unit at a time and comes back empty for the next in line.")
                }, {
                    "term": qsTr("Troops"),
                    "text": qsTr("Men on the water cannot run or close ranks, so every hit lands harder.")
                }],
            "unavailable": qsTr("Move troops next to a river raft"),
            "invoke": function () {
                if (book.game_ready() && game.orders.cross_raft) {
                    game.orders.cross_raft();
                    book.update_action_states();
                }
            }
        }, {
            "id": "aura",
            "label": qsTr("Aura"),
            "hint": qsTr("The commander empowers the troops around him for a while, then must recharge."),
            "unavailable": qsTr("Select a ready commander to activate the aura"),
            "invoke": function () {
                if (book.game_ready() && game.commander.trigger_aura) {
                    game.commander.trigger_aura();
                    book.update_action_states();
                }
            }
        }, {
            "id": "lead_commander",
            "label": qsTr("Lead Commander"),
            "shortLabel": qsTr("Lead"),
            "binding": "global.toggle_control_mode",
            "hint": qsTr("Step into your commander's boots to fight and lead troops directly from the battlefield."),
            "details": [{
                    "term": qsTr("Mode"),
                    "text": qsTr("Switches between tactical RTS view and 3rd-person direct commander combat.")
                }, {
                    "term": qsTr("Return"),
                    "text": qsTr("Press %1 again at any time to return to the tactical battle view.").arg(InputBindings.display_shortcut_for("global.toggle_control_mode"))
                }],
            "unavailable": qsTr("Select your commander to take direct control"),
            "invoke": function () {
                if (book.game_ready() && game.commander.toggle_mode)
                    game.commander.toggle_mode();
            }
        }, {
            "id": "formation",
            "label": qsTr("Formation"),
            "shortLabel": qsTr("Form"),
            "binding": "rts.order_formation",
            "needsTroops": true,
            "activeFromPlacing": true,
            "hint": qsTr("Face one troop or arrange several troops into an army formation. Guard and Hold set their stance separately."),
            "details": [{
                    "term": qsTr("Give it"),
                    "text": qsTr("Drag a line to set frontage. The arrow shows the front. With one troop, drag toward the direction to face.")
                }, {
                    "term": qsTr("Mixed groups"),
                    "text": qsTr("Works even when builders or commanders are selected alongside your troops.")
                }],
            "unavailable": qsTr("Select a troop to set its facing or several to form an army"),
            "invoke": function () {
                if (book.game_ready() && game.placement.on_formation_command)
                    game.placement.on_formation_command();
            }
        }]

    readonly property var primaryCommandIds: ["attack", "guard", "patrol", "hold", "stop"]
    readonly property var contextualCommandIds: ["lead_commander", "formation", "build", "collect", "auto_gather", "repair", "dismantle", "divide", "join", "deliver", "rally", "aura", "gate", "roll_stones", "cross_raft", "heal"]
    property var primaryCommands: []
    property var contextualCommands: []

    function command_by_id(actionId) {
        for (var i = 0; i < book.commands.length; ++i) {
            if (book.commands[i].id === actionId)
                return book.commands[i];
        }
        return null;
    }

    function commands_for_ids(ids) {
        var out = [];
        for (var i = 0; i < ids.length; ++i) {
            var entry = book.command_by_id(ids[i]);
            if (entry)
                out.push(entry);
        }
        return out;
    }

    // A held click must survive a poll when the same commands are still offered.
    function same_commands(current, ids) {
        return current.length === ids.length && current.every((entry, i) => entry.id === ids[i]);
    }

    function refresh_commands(force) {
        // An order that nobody selected could ever carry out takes no stone.
        var primary = book.primaryCommandIds.filter(id => {
                const state = book.action_state(id);
                return !state.hidden && (state.eligibleCount > 0 || state.placing || book.selection_count === 0);
            });
        if (force || !same_commands(book.primaryCommands, primary))
            book.primaryCommands = book.commands_for_ids(primary);
        var contextual = book.contextual_command_ids();
        if (force || !same_commands(book.contextualCommands, contextual))
            book.contextualCommands = book.commands_for_ids(contextual);
    }

    function contextual_command_ids() {
        var out = [];
        for (var i = 0; i < book.contextualCommandIds.length; ++i) {
            var entry = book.command_by_id(book.contextualCommandIds[i]);
            if (!entry)
                continue;
            var state = book.action_state(entry.id);
            if (entry.id === "formation") {
                if (state.eligibleCount > 0 || state.active || state.placing)
                    out.push(entry.id);
                continue;
            }
            var isCurrentMode = entry.mode && book.current_command_mode === entry.mode;
            if (state.eligibleCount > 0 || state.active || state.mixed || state.placing || state.passive || isCurrentMode)
                out.push(entry.id);
        }
        return out;
    }

    function hotkey_for(entry) {
        if (!entry.binding)
            return "";
        var rev = InputBindings.revision;
        void rev;
        return InputBindings.display_shortcut_for(entry.binding);
    }

    function invoke_command_by_id(commandId) {
        var entry = book.command_by_id(commandId);
        if (!entry)
            return false;
        var state = book.action_state(commandId);
        var isCurrentMode = entry.mode && book.current_command_mode === entry.mode;
        if (state.passive || (entry.needsTroops && !book.has_movable_units) || (!entry.ignoreActionState && !state.enabled && !isCurrentMode && !state.placing))
            return false;
        book.invoke_command(entry);
        return true;
    }

    function invoke_command(entry) {
        if (entry.invoke) {
            entry.invoke();
            return;
        }
        if (entry.mode) {
            var wasActive = book.current_command_mode === entry.mode;
            book.command_mode_changed(wasActive ? "normal" : entry.mode);
        }
    }

    // What a stone shows of an order, in one record.
    function face_of(entry) {
        var state = book.action_state(entry.id);
        var one_faces = entry.id === "formation" && state.eligibleCount === 1;
        var here = entry.mode && book.current_command_mode === entry.mode && book.has_movable_units;
        return {
            "label": one_faces ? qsTr("Face troop") : entry.id === "auto_gather" && state.active ? entry.label + " · " + book.gather_priority_short(book.detail_of(state).priority || "") : entry.label,
            "short_label": one_faces ? qsTr("Face") : entry.shortLabel || entry.label,
            "hotkey": book.hotkey_for(entry),
            "details": book.command_details(entry, state),
            "status": state.passive ? qsTr("Auto") : book.command_status(entry, state),
            "cooldown": book.command_cooldown(entry, state),
            "reason": book.unavailable_reason(entry, state),
            "blocked": state.passive || (!!entry.needsTroops && !book.has_movable_units) || (!entry.ignoreActionState && !state.enabled),
            "active": entry.activeFromPlacing ? state.placing : entry.mode ? here : state.active,
            "placing": state.placing,
            "passive": state.passive,
            "coverage": state.eligibleCount > 0 && state.activeCount > 0 && state.activeCount < state.eligibleCount ? qsTr("%1 of %2").arg(state.activeCount).arg(state.eligibleCount) : ""
        };
    }

    Component.onCompleted: {
        update_action_states();
        refresh_selection();
        refresh_commands(true);
    }
    onSelection_tickChanged: {
        update_action_states();
        refresh_selection();
        refresh_commands(false);
    }
    onAction_statesChanged: refresh_commands(false)
    onCurrent_command_modeChanged: refresh_commands(false)
    onTutorialFocusActionsChanged: refresh_commands(false)
    onCommandsChanged: refresh_commands(true)

    Timer {
        id: recentOrderClear

        repeat: false
        onTriggered: book.recent_order_text = ""
    }

    Connections {
        function onCursor_mode_changed() {
            book.update_action_states();
        }

        function onSelected_units_changed() {
            book.refresh_selection();
        }

        target: book.game_ready() ? game : null
    }

    Connections {
        function onModelReset() {
            book.refresh_selection();
        }

        function onDataChanged() {
            book.refresh_selection();
        }

        ignoreUnknownSignals: true
        target: book.game_ready() ? game.selected_units_model : null
    }

    Timer {
        interval: 500
        repeat: true
        running: book.aura_is_ticking()
        onTriggered: book.update_action_states()
    }

    Connections {
        target: (typeof game !== "undefined" && game) ? game.orders : null
        ignoreUnknownSignals: true

        function onContext_actions_changed() {
            if (book.selection_count > 0 && book.game_ready())
                book.update_action_states();
        }
    }

    Connections {
        function onPlacing_construction_changed() {
            book.update_action_states();
        }

        function onPlacing_formation_changed() {
            book.update_action_states();
        }

        target: book.game_ready() ? game.placement : null
    }
}
