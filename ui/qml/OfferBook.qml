import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

// Everything the selected building or crew can make, buy, study or put up, as one list
// of offers: what it is called, what it costs, whether it can be had now, and how it is
// ordered. It draws nothing.
Item {
    id: book

    property int selection_tick: 0
    property bool build_mode_active: false
    property bool placing_rally: false
    property var production: null
    property var placement: null
    property var player_state: null

    signal recruit_unit(string unit_type)
    signal rally_mode_toggled
    signal builder_construction(string item_type)

    // The building or crew that is selected, and what it says about itself.
    readonly property var structure: book.ask("selected_structure_state", ({}))
    readonly property var barracks: book.ask("selected_state", book.default_production_state())
    readonly property var temple: book.ask("selected_temple_state", book.default_production_state())
    readonly property var home: book.ask("selected_home_state", book.default_production_state())
    readonly property var hiring: book.ask("selected_hiring_state", ({}))
    readonly property var research: book.ask("selected_research_state", ({}))
    readonly property var market: book.ask("selected_marketplace_state", ({}))
    readonly property var farm: book.ask("selected_farm_state", ({}))
    readonly property var crew: book.ask("selected_builder_state", ({}))
    readonly property var ally_call: (book.selection_tick, book.has_selected_type("barracks") && book.production.ally_call_state ? book.production.ally_call_state(book.production.selected_building_id()) : ({}))
    readonly property var allies: (book.selection_tick, book.market.has_marketplace && book.production.marketplace_allies ? book.production.marketplace_allies() : [])

    // What is being given to an ally: whom, what and how much. Each click takes the next.
    property bool exchanging: false
    property int exchange_ally: 0
    property int exchange_good: 0
    property int exchange_amount: 1
    readonly property var exchange_amounts: [25, 50, 100, 200]
    readonly property var exchange_goods: ["gold", "food", "wood", "stone", "iron"]

    readonly property var offers: {
        const groups = [book.barracks_offers(), book.hiring_offers(), book.research_offers(), book.temple_offers(), book.home_offers(), book.crew_offers(), book.market_offers()];
        const first = groups.find(group => group.length > 0) || [];
        first.filter(offer => offer.slot).slice(0, 9).forEach((offer, index) => offer.hotkey = (book.build_mode_active ? "" : "Alt+") + (index + 1));
        return [].concat(...groups);
    }

    onStructureChanged: {
        if (!book.market.has_marketplace)
            book.exchanging = false;
    }

    function ask(question, otherwise) {
        void book.selection_tick;
        return book.production && book.production[question] ? book.production[question]() || otherwise : otherwise;
    }

    function has_selected_type(type) {
        void book.selection_tick;
        return !!(book.production && book.production.has_selected_type && book.production.has_selected_type(type));
    }

    function take(offer) {
        if (!offer.enabled && !offer.repeating) {
            Design.UiSound.warning();
            return;
        }
        Design.UiSound.activate();
        offer.run();
    }

    // Digits alone place buildings while the crew is choosing one; with Alt they work always.
    function trigger_hotkey_slot(slot_index, bare_digit) {
        if (bare_digit && !(book.build_mode_active && book.has_selected_type("builder")))
            return false;
        const offer = book.offers.filter(entry => entry.slot)[slot_index];
        if (!offer)
            return false;
        book.take(offer);
        return true;
    }

    // How far the thing in the making has come.
    function progress_of(prod) {
        return prod.in_progress && prod.build_time > 0 ? 1 - Math.min(1, Math.max(0, prod.time_remaining || 0) / prod.build_time) : 0;
    }

    function priced(costs, reserve_held) {
        const held = book.current_resources();
        return costs.map(cost => ({
                        "key": cost.key,
                        "amount": cost.amount,
                        "lacking": cost.key === "reserve" ? (reserve_held || 0) < cost.amount : book.resource_amount(held, cost.key) < cost.amount
                    }));
    }

    function reserve_advice(prod) {
        if (!prod.has_barracks && !prod.has_temple)
            return "";
        if (prod.homes_exhausted)
            return qsTr("All Homes have raised their last civilian. Build a Home or research Housing.");
        if (prod.has_temple)
            return qsTr("Select civilians and use Deliver on this temple to replenish its reserve.");
        return qsTr("A Home raises civilians for food. They walk to a barracks with room, or you can use Deliver to choose one. Each arrival adds %1 reserve.").arg(prod.delivery_grant || 18);
    }

    function reserve_forecast(prod) {
        const lines = [];
        if (prod.active_home_rate !== undefined)
            lines.push(qsTr("Active Homes across your army · ~%1 reserve/min while raising civilians").arg(prod.active_home_rate));
        if (prod.levy_amount > 0)
            lines.push(qsTr("Local levy · %1/min · +%2 in %3 s").arg(prod.levy_rate).arg(prod.levy_amount).arg(Math.ceil(prod.levy_seconds)));
        if (prod.incoming > 0)
            lines.push(qsTr("%1 en route · Next +%2 in ~%3 s by direct route").arg(prod.incoming).arg(prod.next_amount).arg(prod.delivery_eta));
        return lines.join("\n");
    }

    function recruit_offer(prod, card, tooltip) {
        const type = card.unit_type;
        const info = book.get_unit_production_info(type, prod.nation_id);
        const waiting = Array.from(prod.production_queue || []);
        const state = book.recruit_card_state(prod, info, (prod.in_progress ? 1 : 0) + (prod.queue_size || 0), type);
        const training = prod.in_progress === true && (prod.product_type || "archer") === type;
        return {
            "key": type,
            "slot": true,
            "group": "troops",
            "picture": type,
            "nation": prod.nation_id,
            "label": (info && info.display_name) || card.fallback_name,
            "costs": book.priced(book.cost_entries(book.reserve_cost(info), (info && info.resource_costs) || {}, true), prod.manpower_available),
            "enabled": state.enabled,
            "reason": state.reason,
            "tooltip": [tooltip || book.recruit_tooltip(info, card.fallback_name, card.build_time, card.carthage_only === true), book.reserve_cost(info) > 0 ? book.reserve_advice(prod) : "", book.reserve_forecast(prod)].filter(Boolean).join("\n"),
            "making": training ? book.progress_of(prod) : -1,
            "waiting": waiting.filter(entry => entry === type).length,
            "repeating": prod.repeat_product === type,
            "unit_type": type,
            "run": () => book.recruit_unit(type)
        };
    }

    function rally_offer(nation) {
        return {
            "key": "rally",
            "group": "orders",
            "picture": "rally",
            "nation": nation,
            "label": book.placing_rally ? qsTr("Click Map to Set Rally") : qsTr("Set Rally Point"),
            "enabled": true,
            "chosen": book.placing_rally,
            "tooltip": qsTr("Set where newly recruited units will gather.\nRight-click to cancel."),
            "run": () => book.rally_mode_toggled()
        };
    }

    function barracks_offers() {
        const prod = book.barracks;
        if (!book.has_selected_type("barracks"))
            return [];
        const list = book.recruit_unit_cards.filter(card => {
                if (card.carthage_only && prod.nation_id !== "carthage")
                    return false;
                const info = book.get_unit_production_info(card.unit_type, prod.nation_id);
                return !(info && (info.recruitable === false || (info.recruited_at && info.recruited_at !== "barracks")));
            }).map(card => book.recruit_offer(prod, card, ""));
        list.push(book.rally_offer(prod.nation_id));
        for (const target of (prod.destinations || [])) {
            const direction = Math.abs(target.dx) > Math.abs(target.dz) ? (target.dx > 0 ? qsTr("East") : qsTr("West")) : (target.dz > 0 ? qsTr("South") : qsTr("North"));
            list.push({
                    "key": "caravan_" + target.id,
                    "group": "orders",
                    "picture": "deliver",
                    "label": qsTr("Send reserve · %1").arg(direction),
                    "enabled": prod.manpower_available >= prod.caravan_size && target.room >= prod.caravan_size,
                    "reason": target.room < prod.caravan_size ? qsTr("No room after incoming deliveries") : qsTr("Requires %1 reserve").arg(prod.caravan_size),
                    "tooltip": qsTr("Send %1 reserve by wagon to the barracks %2 units away to the %3 (%4 held). Guard it on the road. A destroyed wagon loses its cargo.").arg(prod.caravan_size).arg(Math.round(Math.sqrt(target.dx * target.dx + target.dz * target.dz))).arg(direction).arg(target.reserve),
                    "run": () => book.production.send_reserve(prod.source_id, target.id)
                });
        }
        if (book.ally_call.kind === "defend" && book.ally_call.allies > 0)
            list.push({
                    "key": "call_allies",
                    "group": "orders",
                    "picture": "call",
                    "nation": prod.nation_id,
                    "label": qsTr("Call allies"),
                    "enabled": true,
                    "tooltip": qsTr("Ask allies to defend this barracks.") + (book.ally_call.reason ? "\n" + book.ally_call.reason : ""),
                    "run": () => book.production.call_allies(book.production.selected_building_id())
                });
        return list;
    }

    function hiring_offers() {
        const camp = book.hiring;
        if (camp.has_hiring !== true)
            return [];
        const waiting = Array.from(camp.production_queue || []);
        return Array.from(camp.offers || []).map(offer => {
                const training = camp.in_progress === true && camp.product_type === offer.unit_type && camp.product_nation === offer.nation_id;
                let tooltip = qsTr("%1 · %2s").arg(offer.display_name).arg(Math.round(offer.build_time || 0)) + "\n" + book.format_cost_summary(0, offer.resource_costs || {}, "");
                if (offer.upkeep_per_minute > 0)
                    tooltip += "\n" + qsTr("%1 gold a minute in upkeep").arg(offer.upkeep_per_minute);
                return {
                    "key": offer.key,
                    "slot": true,
                    "group": "troops",
                    "picture": offer.unit_type,
                    "nation": offer.nation_id,
                    "label": offer.display_name,
                    "costs": book.priced(book.cost_entries(book.reserve_cost(offer), offer.resource_costs || {}, true), camp.manpower_available),
                    "enabled": offer.available === true,
                    "reason": offer.blocked_reason || "",
                    "tooltip": tooltip,
                    "making": training ? book.progress_of(camp) : -1,
                    "waiting": waiting.filter(entry => entry === offer.unit_type).length,
                    "unit_type": offer.unit_type,
                    "run": () => book.recruit_unit(offer.key)
                };
            });
    }

    function research_offers() {
        const all = book.research;
        if (!all.housing)
            return [];
        return ["housing", "masonry"].map(key => {
                const study = all[key];
                const left = Math.ceil((all.duration || 0) - (study.elapsed || 0));
                const benefit = key === "housing" ? qsTr("%1 → %2 civilians per home").arg(all.basic_capacity).arg(all.upgraded_capacity) : qsTr("Other buildings +%1% HP").arg(all.health_bonus);
                return {
                    "key": key,
                    "slot": true,
                    "group": "buildings",
                    "picture": key === "housing" ? "home" : "defense_tower",
                    "nation": all.nation_id,
                    "label": key === "housing" ? qsTr("Housing") : qsTr("Masonry"),
                    "note": study.complete ? qsTr("Upgraded") : study.active ? qsTr("Studying · %1s").arg(left) : study.elapsed > 0 ? qsTr("Resume · %1s").arg(left) : qsTr("Study · %1s").arg(left),
                    "enabled": !study.complete && !study.active && !!all.available,
                    "done": !!study.complete,
                    "reason": study.complete ? benefit : study.active ? benefit : qsTr("Select another idle philosopher or wait for this study to finish."),
                    "tooltip": benefit + "\n" + qsTr("Upgrade current and future buildings. Alt+%1").arg(key === "housing" ? 1 : 2),
                    "making": study.active || study.elapsed > 0 ? (study.elapsed || 0) / (all.duration || 1) : -1,
                    "run": () => book.production.start_research(key)
                };
            });
    }

    function temple_offers() {
        const prod = book.temple;
        if (!book.has_selected_type("temple"))
            return [];
        const list = [];
        for (const card of book.temple_recruit_cards) {
            const type = card.unit_type;
            const thinker = type === "philosopher";
            const info = book.get_unit_production_info(type, prod.nation_id);
            const offer = book.recruit_offer(prod, card, qsTr("Recruit %1 · %2s").arg((info && info.display_name) || card.fallback_name).arg(Math.round((info && info.build_time) || card.build_time)) + "\n" + book.format_cost_summary(book.reserve_cost(info), (info && info.resource_costs) || {}, qsTr("reserve")) + "\n" + (thinker ? qsTr("Researches building upgrades. Hurls thunderbolts when ordered to attack.") : qsTr("Healers automatically tend nearby wounded allies.")) + "\n" + (thinker ? qsTr("Philosophers fielded or in training: %1 / %2") : qsTr("Healers fielded or in training: %1 / %2")).arg(prod[type + "_count"] || 0).arg(prod[type + "_limit"] || 0));
            list.push(offer);
            if (offer.making >= 0 || offer.waiting > 0)
                list.push({
                        "key": "cancel_" + type,
                        "group": "orders",
                        "picture": "stop",
                        "nation": prod.nation_id,
                        "label": thinker ? qsTr("Cancel philosopher") : qsTr("Cancel healer"),
                        "enabled": true,
                        "tooltip": qsTr("Cancel the latest order for this unit at this temple and stop repeat training. The cost is forfeited."),
                        "run": () => book.production.cancel_temple_training(type)
                    });
        }
        list.push(book.rally_offer(prod.nation_id));
        return list;
    }

    function home_offers() {
        const prod = book.home;
        if (!book.has_selected_type("home"))
            return [];
        const offer = book.recruit_offer(prod, {
                "unit_type": "civilian",
                "fallback_name": EconomyGuide.item_label("civilian"),
                "build_time": 5
            }, "");
        const raised = (prod.produced_count || 0) + (prod.in_progress ? 1 : 0) + (prod.queue_size || 0);
        offer.enabled = offer.enabled && prod.has_home === true && raised < (prod.max_units || 0);
        if (prod.max_units > 0 && raised >= prod.max_units)
            offer.reason = qsTr("No households left. Build another Home or research Housing.");
        return [offer, book.sending_offer(prod)];
    }

    // Whether a home raises its people and sends them off by itself.
    function sending_offer(prod) {
        const by_itself = prod.reports_to_barracks !== false;
        return {
            "key": "sending",
            "group": "orders",
            "picture": "deliver",
            "nation": prod.nation_id,
            "label": qsTr("Send civilians"),
            "note": by_itself ? qsTr("by itself") : qsTr("on your word"),
            "enabled": prod.has_home === true,
            "chosen": by_itself,
            "tooltip": by_itself ? qsTr("This home raises its civilians while food allows, and they walk to a barracks with room on their own. Click to recruit and deliver them yourself.") : qsTr("This home waits for you. Recruit civilians here and send them to a barracks with Deliver. Click to let it do both by itself."),
            "run": () => book.production.set_home_reporting(!by_itself)
        };
    }

    // What the selected house has to tell besides its walls: a line for its stone, whether
    // something runs short there, the facts to read, and what to do about it.
    readonly property var house: {
        if (book.barracks.has_barracks === true)
            return book.troop_house(book.barracks);
        if (book.temple.has_temple === true)
            return book.troop_house(book.temple);
        if (book.home.has_home === true)
            return {
                "line": qsTr("%1 of %2 raised").arg(book.home.produced_count || 0).arg(book.home.max_units || 0),
                "short": book.home.max_units > 0 && book.home.produced_count >= book.home.max_units,
                "advice": book.home.max_units > 0 && book.home.produced_count >= book.home.max_units ? qsTr("No households left. Build another Home or research Housing.") : ""
            };
        if (book.farm.has_farm === true)
            return book.farm_house(book.farm);
        if (book.hiring.has_hiring === true)
            return book.hiring_house(book.hiring);
        return ({});
    }

    function fact(term, text) {
        return {
            "term": term,
            "text": String(text)
        };
    }

    function troop_house(prod) {
        return {
            "line": qsTr("Reserve %1 / %2").arg(prod.manpower_available || 0).arg(prod.max_units || 0),
            "short": prod.reserve_short === true,
            "facts": book.reserve_forecast(prod) ? [book.fact(qsTr("Replenishment"), book.reserve_forecast(prod))] : [],
            "advice": prod.reserve_short || prod.homes_exhausted ? book.reserve_advice(prod) : ""
        };
    }

    function farm_house(farm) {
        const facts = [book.fact(qsTr("Harvest"), qsTr("%1 food").arg(farm.yield || 0)), book.fact(qsTr("Harvests so far"), farm.harvests || 0)];
        return {
            "line": farm.ripe ? qsTr("Ripe") : qsTr("%1% grown").arg(Math.round((farm.growth || 0) * 100)),
            "facts": farm.ripe ? facts : [book.fact(qsTr("Ripe"), qsTr("in %1 s").arg(Math.ceil(farm.seconds_to_ripe || 0)))].concat(facts),
            "advice": !farm.ripe ? "" : farm.claimed ? qsTr("A builder is on its way to harvest.") : qsTr("Send a builder with Collect, or leave Auto Gather running.")
        };
    }

    function hiring_house(camp) {
        const facts = [];
        if (camp.building_type === "mercenary_camp")
            facts.push(book.fact(qsTr("Upkeep"), qsTr("%1 gold a minute").arg(camp.upkeep_per_minute || 0)), book.fact(qsTr("Trade brings"), qsTr("%1 gold a minute").arg(camp.income_per_minute || 0)));
        const waiting = (camp.in_progress ? 1 : 0) + Array.from(camp.production_queue || []).length;
        if (waiting > 0)
            facts.push(book.fact(qsTr("Queued"), qsTr("%1 of %2").arg(waiting).arg(camp.queue_limit || 0)));
        return {
            "line": camp.squad_limit > 0 ? qsTr("Elephants %1 / %2").arg(camp.committed_squads || 0).arg(camp.squad_limit) : "",
            "facts": facts
        };
    }

    function crew_offers() {
        if (!book.has_selected_type("builder"))
            return [];
        const crew = book.crew;
        const allowed = Array.from(crew.buildable_items || []);
        return book.card_specs.filter(spec => allowed.includes(spec.item_type)).map(spec => {
                const type = spec.item_type;
                const info = book.get_construction_info(type);
                const state = book.construction_card_state(crew, info, type);
                const crewed = info.crew_required > 0 ? "\n" + qsTr("%1 builders join the crew when construction finishes.").arg(info.crew_required) : "";
                return {
                    "key": type,
                    "slot": true,
                    "site": true,
                    "group": spec.engine ? "troops" : "buildings",
                    "picture": spec.picture || type,
                    "nation": crew.nation_id,
                    "label": spec.short_label || spec.label,
                    "costs": book.priced(book.cost_entries(0, info.resource_costs || {}, false), 0),
                    "enabled": state.enabled,
                    "reason": state.reason,
                    "tooltip": spec.tooltip.arg(spec.description + crewed).arg(book.format_cost_summary(0, info.resource_costs || {}, qsTr("reserve"))).arg((info.build_time || spec.default_build_time).toFixed(0)),
                    "making": crew.in_progress && crew.product_type === type ? book.progress_of(crew) : -1,
                    "run": () => book.builder_construction(type)
                };
            });
    }

    function market_offers() {
        const market = book.market;
        if (!market.has_marketplace)
            return [];
        if (book.exchanging && book.allies.length > 0)
            return book.exchange_offers();
        const lot = Math.max(0, market.trade_quantity || 0);
        const list = [];
        for (const buying of [true, false]) {
            for (const spec of book.marketplace_trade_specs) {
                const price = book.trade_price(buying ? market.buy_prices : market.sell_prices, spec.key);
                const goods = spec.label;
                const enough = buying ? book.resource_amount(book.current_resources(), "gold") >= price : book.resource_amount(book.current_resources(), spec.key) >= lot;
                list.push({
                        "key": (buying ? "buy_" : "sell_") + spec.key,
                        "group": "goods",
                        "picture": spec.key,
                        "pieces": 4,
                        "label": (buying ? qsTr("Buy %1 %2") : qsTr("Sell %1 %2")).arg(lot).arg(goods),
                        "costs": [{
                                "key": "gold",
                                "amount": price,
                                "lacking": buying && !enough
                            }],
                        "enabled": enough,
                        "reason": buying ? qsTr("Not enough gold: %1 needed").arg(price) : qsTr("Not enough %1: %2 needed").arg(goods).arg(lot),
                        "tooltip": buying ? qsTr("Spend %1 gold for %2 %3").arg(price).arg(lot).arg(goods) : qsTr("Sell %1 %2 for %3 gold").arg(lot).arg(goods).arg(price),
                        "run": () => buying ? book.production.marketplace_buy(spec.key) : book.production.marketplace_sell(spec.key)
                    });
            }
        }
        if (book.allies.length > 0)
            list.push({
                    "key": "allies",
                    "group": "orders",
                    "picture": "call",
                    "nation": market.nation_id,
                    "label": qsTr("Allies"),
                    "enabled": true,
                    "tooltip": qsTr("Give goods to an ally, or ask one for them."),
                    "run": () => book.exchanging = true
                });
        return list;
    }

    function exchange_offers() {
        const ally = book.allies[book.exchange_ally % book.allies.length];
        const good = book.exchange_goods[book.exchange_good];
        const amount = book.exchange_amounts[book.exchange_amount];
        const held = book.resource_amount(book.current_resources(), good);
        const nation = book.market.nation_id;
        return [{
                "key": "exchange_ally",
                "group": "orders",
                "picture": "call",
                "nation": nation,
                "label": ally.name,
                "note": qsTr("Ally"),
                "enabled": true,
                "tooltip": qsTr("Click for the next ally."),
                "run": () => book.exchange_ally = (book.exchange_ally + 1) % book.allies.length
            }, {
                "key": "exchange_good",
                "group": "goods",
                "picture": good,
                "pieces": 1 + book.exchange_amount * 2,
                "label": qsTr("%1 %2").arg(amount).arg(EconomyGuide.resource_label(good)),
                "note": qsTr("Next goods"),
                "enabled": true,
                "tooltip": qsTr("Click for the next kind of goods."),
                "run": () => book.exchange_good = (book.exchange_good + 1) % book.exchange_goods.length
            }, {
                "key": "exchange_amount",
                "group": "goods",
                "picture": good,
                "pieces": 9,
                "label": qsTr("More"),
                "note": qsTr("25 to 200"),
                "enabled": true,
                "tooltip": qsTr("Click for the next amount."),
                "run": () => book.exchange_amount = (book.exchange_amount + 1) % book.exchange_amounts.length
            }, {
                "key": "exchange_send",
                "group": "orders",
                "picture": "deliver",
                "nation": nation,
                "label": qsTr("Send"),
                "enabled": held >= amount,
                "reason": qsTr("Not enough %1: %2 needed").arg(EconomyGuide.resource_label(good)).arg(amount),
                "tooltip": qsTr("Give %1 %2 to %3").arg(amount).arg(EconomyGuide.resource_label(good)).arg(ally.name),
                "run": () => book.production.send_to_ally(ally.owner_id, good, amount)
            }, {
                "key": "exchange_request",
                "group": "orders",
                "picture": "call",
                "nation": nation,
                "label": qsTr("Request"),
                "enabled": ally.is_ai === true,
                "reason": qsTr("Only a commander led by the computer can be asked."),
                "tooltip": qsTr("Ask %1 for %2 %3. A generous commander with plenty to spare says yes; a warlike or poor one keeps it.").arg(ally.name).arg(amount).arg(EconomyGuide.resource_label(good)),
                "run": () => book.production.request_from_ally(ally.owner_id, good, amount)
            }, {
                "key": "exchange_done",
                "group": "orders",
                "picture": "stop",
                "nation": nation,
                "label": qsTr("Back"),
                "enabled": true,
                "tooltip": qsTr("Back to the market."),
                "run": () => book.exchanging = false
            }];
    }

    readonly property var recruit_unit_cards: [{
            "unit_type": "archer",
            "fallback_name": "Archer",
            "build_time": 5
        }, {
            "unit_type": "swordsman",
            "fallback_name": "Swordsman",
            "build_time": 7
        }, {
            "unit_type": "spearman",
            "fallback_name": "Spearman",
            "build_time": 6
        }, {
            "unit_type": "horse_swordsman",
            "fallback_name": qsTr("Mounted Knight"),
            "build_time": 10
        }, {
            "unit_type": "horse_archer",
            "fallback_name": qsTr("Horse Archer"),
            "build_time": 9
        }, {
            "unit_type": "horse_spearman",
            "fallback_name": qsTr("Horse Spearman"),
            "build_time": 9
        }, {
            "unit_type": "builder",
            "fallback_name": "Builder",
            "build_time": 6
        }, {
            "unit_type": "elephant",
            "fallback_name": qsTr("War Elephant"),
            "build_time": 20,
            "carthage_only": true
        }]

    readonly property var temple_recruit_cards: [{
            "unit_type": "healer",
            "fallback_name": qsTr("Healer"),
            "build_time": 8
        }, {
            "unit_type": "philosopher",
            "fallback_name": qsTr("Philosopher"),
            "build_time": 30
        }]

    readonly property var marketplace_trade_specs: [{
            "key": "food",
            "label": qsTr("Food")
        }, {
            "key": "wood",
            "label": qsTr("Wood")
        }, {
            "key": "stone",
            "label": qsTr("Stone")
        }, {
            "key": "iron",
            "label": qsTr("Iron")
        }]

    function default_production_state() {
        return {
            "has_barracks": false,
            "produced_count": 0,
            "max_units": 0,
            "queue_size": 0,
            "in_progress": false,
            "production_queue": [],
            "product_type": "",
            "villager_cost": 1,
            "manpower_available": 0,
            "build_time": 0,
            "time_remaining": 0,
            "nation_id": "",
            "has_home": false,
            "has_temple": false
        };
    }

    function get_unit_production_info(unit_type, nation_id) {
        if (book.production && book.production.unit_info)
            return book.production.unit_info(unit_type, nation_id || "");
        return {
            "cost": 50,
            "resource_costs": {},
            "build_time": 5,
            "individuals_per_unit": 1,
            "display_name": unit_type
        };
    }

    function get_construction_info(item_type) {
        if (book.production && book.placement)
            return book.placement.get_construction_info(item_type || "");
        return {
            "build_time": 10,
            "resource_costs": {},
            "display_name": item_type
        };
    }

    function current_resources() {
        if (book.production && book.player_state && book.player_state.resources)
            return book.player_state.resources;
        return {};
    }

    function reserve_cost(info) {
        if (!info)
            return 0;
        return Math.max(0, info.cost || 0);
    }

    function resource_amount(costs, key) {
        if (!costs || costs[key] === undefined)
            return 0;
        return Math.max(0, costs[key] || 0);
    }

    function missing_resource_amounts(costs) {
        var resources = current_resources();
        var missing = {};
        for (var i = 0; i < EconomyGuide.resourceOrder.length; ++i) {
            var key = EconomyGuide.resourceOrder[i];
            var shortfall = resource_amount(costs, key) - resource_amount(resources, key);
            if (shortfall > 0)
                missing[key] = shortfall;
        }
        return missing;
    }

    function can_afford_resource_costs(costs) {
        return Object.keys(missing_resource_amounts(costs)).length === 0;
    }

    function missing_resource_reason(costs) {
        var missing = missing_resource_amounts(costs);
        var reason = qsTr("Need %1").arg(EconomyGuide.missing_summary(missing));
        if (missing.iron && resource_amount(current_resources(), "gold") > 0)
            reason += "\n" + (owned_marketplaces() > 0 ? qsTr("Your marketplace sells iron for gold.") : qsTr("Build a marketplace to buy iron with gold."));
        return reason;
    }

    function owned_marketplaces() {
        if (typeof game === 'undefined' || !game.economy || !game.economy.help)
            return 0;
        return game.economy.help.marketplace_count || 0;
    }

    function cost_entries(reserveCost, resourceCosts, includeReserve) {
        var entries = [];
        if (includeReserve && reserveCost > 0)
            entries.push({
                    "key": "reserve",
                    "amount": reserveCost
                });
        var ordered = EconomyGuide.resourceOrder;
        for (var i = 0; i < ordered.length; ++i) {
            var key = ordered[i];
            var amount = resource_amount(resourceCosts, key);
            if (amount > 0)
                entries.push({
                        "key": key,
                        "amount": amount
                    });
        }
        return entries;
    }

    function format_cost_summary(reserveCost, resourceCosts, reserveLabel) {
        var parts = [];
        if (reserveCost > 0)
            parts.push(qsTr("%1 %2").arg(reserveCost).arg(reserveLabel));
        for (var i = 0; i < EconomyGuide.resourceOrder.length; ++i) {
            var key = EconomyGuide.resourceOrder[i];
            var amount = resource_amount(resourceCosts, key);
            if (amount > 0)
                parts.push(qsTr("%1 %2").arg(amount).arg(EconomyGuide.resource_label(key)));
        }
        return parts.join(", ");
    }

    function trade_price(priceMap, key) {
        if (!priceMap || priceMap[key] === undefined)
            return 0;
        return Math.max(0, priceMap[key] || 0);
    }

    function recruit_tooltip(unitInfo, fallbackName, fallbackTime, carthageOnly) {
        var name = (unitInfo && unitInfo.display_name) || fallbackName;
        var cost = book.format_cost_summary(book.reserve_cost(unitInfo), (unitInfo && unitInfo.resource_costs) || {}, qsTr("reserve"));
        var time = ((unitInfo && unitInfo.build_time) || fallbackTime).toFixed(0);
        if (carthageOnly)
            return qsTr("Recruit %1\nCost: %2\nBuild time: %3s\nCarthage exclusive").arg(name).arg(cost).arg(time);
        return qsTr("Recruit %1\nCost: %2\nBuild time: %3s\nShift-click queues five, Ctrl-click keeps recruiting").arg(name).arg(cost).arg(time);
    }

    function recruit_card_state(prod, unitInfo, queueTotal, unitType) {
        var reserveCost = reserve_cost(unitInfo);
        if (!(prod.has_barracks || prod.has_home || prod.has_temple))
            return {
                "enabled": false,
                "reason": qsTr("Cannot recruit")
            };
        if (unitType === "healer" && prod.healer_limit > 0 && prod.healer_count >= prod.healer_limit)
            return {
                "enabled": false,
                "reason": qsTr("Healer limit reached (%1 / %2 fielded or in training)").arg(prod.healer_count).arg(prod.healer_limit)
            };
        if (unitType === "philosopher" && prod.philosopher_limit > 0 && prod.philosopher_count >= prod.philosopher_limit)
            return {
                "enabled": false,
                "reason": qsTr("Philosopher limit reached (%1 / %2 fielded or in training)").arg(prod.philosopher_count).arg(prod.philosopher_limit)
            };
        var queueLimit = prod.has_barracks ? 10 : 5;
        if (queueTotal >= queueLimit)
            return {
                "enabled": false,
                "reason": qsTr("Queue is full (%1/%1)").arg(queueLimit)
            };
        if ((prod.manpower_available || 0) < reserveCost)
            return {
                "enabled": false,
                "reason": qsTr("Not enough reserve")
            };
        if (!can_afford_resource_costs(unitInfo.resource_costs || {}))
            return {
                "enabled": false,
                "reason": missing_resource_reason(unitInfo.resource_costs || {})
            };
        return {
            "enabled": true,
            "reason": ""
        };
    }

    function construction_card_state(builderProd, constructionInfo, itemType) {
        var crewRequired = constructionInfo.crew_required || 0;
        if (crewRequired > (builderProd.available_builders || 0))
            return {
                "enabled": false,
                "reason": qsTr("Select at least %1 living builders to crew this siege engine.").arg(crewRequired)
            };
        var wallItem = itemType === "wall_segment" || itemType === "wall_gate" || itemType === "wall_ladder";
        if (builderProd.in_progress && !builderProd.gathering && wallItem)
            return {
                "enabled": false,
                "reason": qsTr("The builders are busy. Walls can be planned once they finish, or with another builder squad.")
            };
        if (itemType !== "wall_gate" && itemType !== "defense_tower" && !can_afford_resource_costs(constructionInfo.resource_costs || {}))
            return {
                "enabled": false,
                "reason": missing_resource_reason(constructionInfo.resource_costs || {})
            };
        return {
            "enabled": true,
            "reason": ""
        };
    }

    readonly property var card_specs: [{
            "item_type": "barricade",
            "label": EconomyGuide.item_label("barricade"),
            "picture": "wall_segment",
            "description": EconomyGuide.item_purpose("barricade"),
            "tooltip": qsTr("Build Barricade\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 5
        }, {
            "item_type": "burning_oil",
            "label": EconomyGuide.item_label("burning_oil"),
            "picture": "defense_tower",
            "description": EconomyGuide.item_purpose("burning_oil"),
            "tooltip": qsTr("Build Burning Oil\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 14
        }, {
            "item_type": "snare_trap",
            "label": EconomyGuide.item_label("snare_trap"),
            "picture": "wall_ladder",
            "description": EconomyGuide.item_purpose("snare_trap"),
            "tooltip": qsTr("Build Snare Trap\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 4
        }, {
            "item_type": "spikes",
            "label": EconomyGuide.item_label("spikes"),
            "picture": "spearman",
            "description": EconomyGuide.item_purpose("spikes"),
            "tooltip": qsTr("Build Spikes\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 6
        }, {
            "item_type": "incendiary_barrel",
            "label": EconomyGuide.item_label("incendiary_barrel"),
            "picture": "catapult",
            "description": EconomyGuide.item_purpose("incendiary_barrel"),
            "tooltip": qsTr("Build Incendiary Barrel\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 7
        }, {
            "item_type": "home",
            "label": qsTr("Home"),
            "description": qsTr("Raises civilians for delivery to your barracks"),
            "tooltip": qsTr("Build Home\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 10
        }, {
            "item_type": "farm",
            "label": qsTr("Farm"),
            "description": qsTr("Grows grain in cycles\nBuilders reap it for the food that recruits civilians"),
            "tooltip": qsTr("Build Farm\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 10
        }, {
            "item_type": "barracks",
            "label": EconomyGuide.item_label("barracks"),
            "description": EconomyGuide.item_purpose("barracks"),
            "tooltip": qsTr("Build Barracks\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 20
        }, {
            "item_type": "marketplace",
            "label": qsTr("Marketplace"),
            "short_label": qsTr("Market"),
            "description": qsTr("Trade building\nBuy or sell resources for gold"),
            "tooltip": qsTr("Build Marketplace\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 10
        }, {
            "item_type": "defense_tower",
            "label": qsTr("Defense Tower"),
            "short_label": qsTr("Tower"),
            "description": qsTr("Stationary defense structure\nShoots arrows at enemies"),
            "tooltip": qsTr("Build Defense Tower\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 20
        }, {
            "item_type": "temple",
            "label": qsTr("Temple"),
            "description": qsTr("Sanctuary of the nation\nWide vision and a durable settlement anchor"),
            "tooltip": qsTr("Build Temple\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 10
        }, {
            "item_type": "wall_segment",
            "label": qsTr("Wall Segment"),
            "short_label": qsTr("Wall"),
            "description": qsTr("Wooden defensive wall\nBlocks enemy movement"),
            "tooltip": qsTr("Build Wall Segment\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 8
        }, {
            "item_type": "wall_gate",
            "label": qsTr("Wall Gate"),
            "short_label": qsTr("Gate"),
            "description": qsTr("Gated opening in a wall\nOpens for your troops and allies"),
            "tooltip": qsTr("Build Wall Gate\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 12
        }, {
            "item_type": "wall_ladder",
            "label": qsTr("Ladder"),
            "description": qsTr("Leans on the town side of your wall\nAnother way up onto the wall walk"),
            "tooltip": qsTr("Build Ladder\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 6
        }, {
            "item_type": "mercenary_camp",
            "label": qsTr("Mercenary Camp"),
            "short_label": qsTr("Mercenaries"),
            "description": qsTr("Hire Gauls, Iberians, Balearic slingers and Numidian horse for gold\nEvery band is paid each minute; also takes in gathered goods"),
            "tooltip": qsTr("Build Mercenary Camp\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 12
        }, {
            "item_type": "elephant_stables",
            "label": qsTr("Elephant Stables"),
            "short_label": qsTr("Stables"),
            "description": qsTr("The only place war elephants come from\nEach costs gold and food, at most eight alive"),
            "tooltip": qsTr("Build Elephant Stables\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 16
        }, {
            "item_type": "fabrica",
            "label": qsTr("Fabrica"),
            "description": qsTr("The legion's armoury\nInfantry cost a third less iron; triarii need one"),
            "tooltip": qsTr("Build Fabrica\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 12
        }, {
            "item_type": "castra",
            "label": qsTr("Castra"),
            "description": qsTr("A marching camp\nTakes in gathered goods and heals troops resting inside"),
            "tooltip": qsTr("Build Castra\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 14
        }, {
            "item_type": "catapult",
            "engine": true,
            "label": qsTr("Catapult"),
            "description": qsTr("Long-range siege weapon\nEffective against structures"),
            "tooltip": qsTr("Build Catapult\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 15
        }, {
            "item_type": "ballista",
            "engine": true,
            "label": qsTr("Ballista"),
            "description": qsTr("Precision siege weapon\nEffective against units"),
            "tooltip": qsTr("Build Ballista\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 12
        }, {
            "item_type": "ram",
            "engine": true,
            "label": qsTr("Battering Ram"),
            "short_label": qsTr("Ram"),
            "description": qsTr("Gate-breaking siege engine\nImmune to most arrows"),
            "tooltip": qsTr("Build Battering Ram\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 14
        }, {
            "item_type": "siege_tower",
            "engine": true,
            "label": qsTr("Siege Tower"),
            "description": qsTr("Docks against an enemy wall\nInfantry beside it climb up and cross"),
            "tooltip": qsTr("Build Siege Tower\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 22
        }]
}
