import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0
import "../../../ui/qml"

// What a selected building or crew has to offer, and what each offer does when taken.
TestCase {
    id: testCase

    name: "OfferBook"

    property var book: null
    property var calls: []

    QtObject {
        id: town

        property string selected: ""
        property var states: ({})
        property var infos: ({})
        property var allies: []

        function has_selected_type(type) {
            return type === selected;
        }

        function selected_state() {
            return states.barracks || null;
        }

        function selected_temple_state() {
            return states.temple || null;
        }

        function selected_home_state() {
            return states.home || null;
        }

        function selected_hiring_state() {
            return states.hiring || null;
        }

        function selected_research_state() {
            return states.research || null;
        }

        function selected_marketplace_state() {
            return states.market || null;
        }

        function selected_builder_state() {
            return states.crew || null;
        }

        function unit_info(type, nation) {
            return infos[type] || {
                "cost": 5,
                "resource_costs": {
                    "food": 20
                },
                "build_time": 8,
                "display_name": type
            };
        }

        function cancel_temple_training(type) {
            testCase.calls.push("cancel " + type);
        }

        function set_home_reporting(active) {
            testCase.calls.push("home by itself " + active);
        }

        function selected_farm_state() {
            return states.farm || ({});
        }

        function start_research(key) {
            testCase.calls.push("study " + key);
        }

        function send_reserve(from, to) {
            testCase.calls.push("send reserve " + from + " " + to);
        }

        function marketplace_buy(key) {
            testCase.calls.push("buy " + key);
        }

        function marketplace_sell(key) {
            testCase.calls.push("sell " + key);
        }

        function marketplace_allies() {
            return allies;
        }

        function send_to_ally(owner, key, amount) {
            testCase.calls.push("send " + owner + " " + key + " " + amount);
        }

        function request_from_ally(owner, key, amount) {
            testCase.calls.push("request " + owner + " " + key + " " + amount);
        }
    }

    QtObject {
        id: prices

        property var infos: ({})

        function get_construction_info(type) {
            return infos[type] || {
                "resource_costs": {
                    "wood": 10
                },
                "build_time": 20
            };
        }
    }

    QtObject {
        id: treasury

        property var resources: ({})
    }

    Component {
        id: bookComponent

        OfferBook {
            production: town
            placement: prices
            player_state: treasury
            onRecruit_unit: unit_type => testCase.calls.push("recruit " + unit_type)
            onBuilder_construction: item_type => testCase.calls.push("build " + item_type)
        }
    }

    function init() {
        testCase.calls = [];
        town.selected = "";
        town.states = {};
        town.infos = {};
        town.allies = [];
        prices.infos = {};
        treasury.resources = {
            "food": 500,
            "wood": 500,
            "stone": 500,
            "iron": 500,
            "gold": 500
        };
        book = createTemporaryObject(bookComponent, testCase);
        verify(book !== null);
        failOnWarning(/Unable to assign|TypeError|ReferenceError|Binding loop/);
    }

    function show(selected, states) {
        town.selected = selected;
        town.states = states;
        book.selection_tick++;
    }

    function offer(key) {
        return book.offers.find(entry => entry.key === key) || null;
    }

    function keys() {
        return book.offers.map(entry => entry.key);
    }

    function barracks(more) {
        return {
            "barracks": Object.assign({
                    "has_barracks": true,
                    "queue_size": 0,
                    "in_progress": false,
                    "production_queue": [],
                    "product_type": "",
                    "manpower_available": 120,
                    "build_time": 10,
                    "time_remaining": 0,
                    "nation_id": "roman_republic"
                }, more || {})
        };
    }

    function temple(more) {
        return {
            "temple": Object.assign({
                    "has_temple": true,
                    "healer_count": 2,
                    "healer_limit": 2,
                    "philosopher_count": 1,
                    "philosopher_limit": 2,
                    "production_queue": ["philosopher"],
                    "queue_size": 1,
                    "in_progress": true,
                    "product_type": "healer",
                    "time_remaining": 10,
                    "build_time": 40,
                    "manpower_available": 10,
                    "nation_id": "roman_republic"
                }, more || {})
        };
    }

    function crew(items, more) {
        return {
            "crew": Object.assign({
                    "nation_id": "roman_republic",
                    "buildable_items": items,
                    "in_progress": false,
                    "available_builders": 5
                }, more || {})
        };
    }

    function test_nothing_selected_offers_nothing() {
        compare(book.offers.length, 0);
        book.production = null;
        book.placement = null;
        book.player_state = null;
        compare(book.offers.length, 0);
        verify(!book.trigger_hotkey_slot(0, false));
    }

    function test_the_barracks_trains_what_its_nation_has() {
        town.infos = {
            "horse_archer": {
                "recruitable": false,
                "display_name": "Horse Archer"
            }
        };
        show("barracks", barracks());
        verify(offer("archer") !== null);
        compare(offer("elephant"), null);
        compare(offer("horse_archer"), null);
        verify(offer("rally") !== null);
        show("barracks", barracks({
                    "nation_id": "carthage"
                }));
        verify(offer("elephant") !== null);
    }

    function test_training_shows_how_far_it_has_come_and_who_waits() {
        show("barracks", barracks({
                    "in_progress": true,
                    "product_type": "archer",
                    "time_remaining": 2.5,
                    "queue_size": 3,
                    "production_queue": ["spearman", "archer", "spearman"],
                    "repeat_product": "archer"
                }));
        fuzzyCompare(offer("archer").making, 0.75, 0.001);
        compare(offer("archer").waiting, 1);
        verify(offer("archer").repeating);
        compare(offer("spearman").waiting, 2);
        verify(offer("spearman").making < 0);
        verify(offer("swordsman").making < 0);
    }

    function test_a_recruit_that_cannot_be_had_says_why_and_is_not_ordered_data() {
        return [{
                "tag": "full_queue",
                "state": {
                    "in_progress": true,
                    "queue_size": 9,
                    "product_type": "archer"
                },
                "food": 500,
                "reason": "Queue is full (10/10)"
            }, {
                "tag": "no_men_left",
                "state": {
                    "manpower_available": 2
                },
                "food": 500,
                "reason": "Not enough reserve"
            }, {
                "tag": "no_food",
                "state": {},
                "food": 5,
                "reason": "Food"
            }];
    }

    function test_a_recruit_that_cannot_be_had_says_why_and_is_not_ordered(data) {
        treasury.resources = {
            "food": data.food,
            "gold": 0
        };
        show("barracks", barracks(data.state));
        const archer = offer("archer");
        verify(!archer.enabled);
        verify(archer.reason.toLowerCase().includes(data.reason.toLowerCase()), archer.reason);
        book.take(archer);
        compare(testCase.calls, []);
    }

    function test_the_price_marks_only_what_is_lacking() {
        town.infos = {
            "archer": {
                "cost": 20,
                "resource_costs": {
                    "wood": 40,
                    "iron": 60
                },
                "display_name": "Archer"
            }
        };
        treasury.resources = {
            "wood": 100,
            "iron": 10
        };
        show("barracks", barracks());
        const lacking = {};
        offer("archer").costs.forEach(cost => lacking[cost.key] = cost.lacking);
        compare(lacking, {
                "reserve": false,
                "wood": false,
                "iron": true
            });
    }

    function test_each_calling_of_the_temple_has_its_own_limit_and_can_be_called_off() {
        show("temple", temple());
        verify(!offer("healer").enabled);
        compare(offer("healer").reason, "Healer limit reached (2 / 2 fielded or in training)");
        verify(offer("philosopher").enabled);
        verify(offer("healer").tooltip.includes("2 / 2"));
        verify(offer("philosopher").tooltip.toLowerCase().includes("research"));
        verify(book.trigger_hotkey_slot(1, false));
        offer("cancel_healer").run();
        offer("cancel_philosopher").run();
        compare(testCase.calls, ["recruit philosopher", "cancel healer", "cancel philosopher"]);
        show("temple", temple({
                    "in_progress": false,
                    "product_type": "",
                    "production_queue": []
                }));
        compare(offer("cancel_healer"), null);
        compare(offer("cancel_philosopher"), null);
    }

    function research(housing, available) {
        return {
            "research": {
                "nation_id": "roman_republic",
                "available": available,
                "duration": 30,
                "basic_capacity": 6,
                "upgraded_capacity": 9,
                "health_bonus": 25,
                "housing": housing,
                "masonry": {
                    "active": false,
                    "complete": false,
                    "elapsed": 0
                }
            }
        };
    }

    function test_a_study_is_begun_interrupted_resumed_and_done() {
        show("philosopher", research({
                    "active": false,
                    "complete": false,
                    "elapsed": 0
                }, 1));
        verify(offer("housing").enabled && offer("masonry").enabled);
        book.take(offer("housing"));
        show("philosopher", research({
                    "active": true,
                    "complete": false,
                    "elapsed": 12
                }, 0));
        fuzzyCompare(offer("housing").making, 0.4, 0.001);
        verify(!offer("housing").enabled);
        verify(!offer("masonry").enabled, "one philosopher studies one thing");
        book.trigger_hotkey_slot(1, false);
        show("philosopher", research({
                    "active": false,
                    "complete": false,
                    "elapsed": 12
                }, 1));
        compare(offer("housing").note, "Resume · 18s");
        verify(offer("housing").enabled);
        show("philosopher", research({
                    "active": false,
                    "complete": true,
                    "elapsed": 30
                }, 1));
        verify(offer("housing").done);
        verify(!offer("housing").enabled);
        book.trigger_hotkey_slot(1, false);
        compare(testCase.calls, ["study housing", "study masonry"]);
    }

    function test_number_keys_follow_the_offers_a_crew_really_has() {
        show("builder", crew(["home", "farm", "barracks", "marketplace", "temple"]));
        compare(offer("defense_tower"), null);
        compare(offer("temple").hotkey, "Alt+5");
        verify(!book.trigger_hotkey_slot(4, true), "a bare digit belongs to the squads");
        book.build_mode_active = true;
        compare(offer("temple").hotkey, "5");
        verify(book.trigger_hotkey_slot(4, true));
        verify(!book.trigger_hotkey_slot(5, true));
        compare(testCase.calls, ["build temple"]);
    }

    function test_a_home_can_be_told_to_wait_for_a_word() {
        const home = {
            "has_home": true,
            "nation_id": "carthage",
            "produced_count": 2,
            "max_units": 5
        };
        show("home", {
                "home": Object.assign({
                        "reports_to_barracks": true
                    }, home)
            });
        verify(offer("sending").chosen, "a home that sends its people is not ringed");
        verify(book.house.line.includes("2") && book.house.line.includes("5"), book.house.line);
        book.take(offer("sending"));
        show("home", {
                "home": Object.assign({
                        "reports_to_barracks": false
                    }, home)
            });
        verify(!offer("sending").chosen);
        book.take(offer("sending"));
        compare(testCase.calls, ["home by itself false", "home by itself true"]);
    }

    function test_a_house_tells_what_it_is_short_of_data() {
        return [{
                "tag": "barracks",
                "states": {
                    "barracks": {
                        "has_barracks": true,
                        "manpower_available": 7,
                        "max_units": 150,
                        "reserve_short": true,
                        "cheapest_recruit_cost": 18,
                        "active_home_rate": 0,
                        "levy_seconds": 11.2,
                        "levy_amount": 4,
                        "levy_rate": 8,
                        "incoming": 36,
                        "next_amount": 18,
                        "delivery_eta": 27
                    }
                },
                "short": true,
                "says": ["8/min · +4 in 12 s", "36 en route · Next +18 in ~27 s"],
                "silent": ["Active Homes"]
            }, {
                "tag": "barracks with homes at work",
                "states": {
                    "barracks": {
                        "has_barracks": true,
                        "manpower_available": 90,
                        "max_units": 150,
                        "active_home_rate": 54,
                        "levy_seconds": 11.2,
                        "levy_amount": 0,
                        "levy_rate": 0,
                        "incoming": 0
                    }
                },
                "short": false,
                "says": ["~54 reserve/min"],
                "silent": ["Local levy", "en route"]
            }, {
                "tag": "ripe farm",
                "states": {
                    "farm": {
                        "has_farm": true,
                        "ripe": true,
                        "yield": 40,
                        "harvests": 3
                    }
                },
                "short": false,
                "says": ["40", "3", "Collect"]
            }, {
                "tag": "mercenary camp",
                "states": {
                    "hiring": {
                        "has_hiring": true,
                        "building_type": "mercenary_camp",
                        "upkeep_per_minute": 25,
                        "income_per_minute": 31
                    }
                },
                "short": false,
                "says": ["25", "31"]
            }];
    }

    function test_a_house_tells_what_it_is_short_of(data) {
        show(data.tag, data.states);
        compare(book.house.short === true, data.short);
        const told = book.house.facts.map(entry => entry.term + " " + entry.text).join("; ") + " " + (book.house.advice || "");
        for (const word of data.says)
            verify(told.includes(word), word + " is missing in: " + told);
        for (const word of (data.silent || []))
            verify(!told.includes(word), word + " has no place in: " + told);
    }

    function test_the_reserve_can_be_sent_to_another_barracks() {
        const barracks = {
            "has_barracks": true,
            "source_id": 7,
            "manpower_available": 40,
            "max_units": 150,
            "caravan_size": 18,
            "destinations": [{
                    "id": 9,
                    "dx": 30,
                    "dz": -40,
                    "room": 100,
                    "reserve": 12
                }, {
                    "id": 11,
                    "dx": -60,
                    "dz": 5,
                    "room": 4,
                    "reserve": 146
                }]
        };
        show("barracks", {
                "barracks": barracks
            });
        const near = offer("caravan_9");
        verify(near.enabled);
        compare(near.note, "50 m");
        verify(near.label.includes("North"), near.label);
        const full = offer("caravan_11");
        verify(!full.enabled, "a full barracks takes no wagon");
        verify(full.label.includes("West") && full.reason !== "", full.label + ": " + full.reason);
        book.take(near);
        compare(testCase.calls, ["send reserve 7 9"]);
        barracks.manpower_available = 17;
        show("barracks", {
                "barracks": barracks
            });
        verify(!offer("caravan_9").enabled, "a wagon leaves only with its full load");
    }

    function test_a_busy_crew_still_takes_the_next_site_but_no_wall() {
        const items = ["home", "wall_segment", "wall_gate", "wall_ladder"];
        show("builder", crew(items, {
                    "in_progress": true,
                    "gathering": true
                }));
        verify(book.offers.every(entry => entry.enabled), "a worker at an ore seam is not busy building");
        show("builder", crew(items, {
                    "in_progress": true,
                    "gathering": false,
                    "product_type": "home",
                    "build_time": 10,
                    "time_remaining": 4
                }));
        verify(offer("home").enabled);
        fuzzyCompare(offer("home").making, 0.6, 0.001);
        for (const piece of items.slice(1)) {
            verify(!offer(piece).enabled, piece);
            verify(offer(piece).reason.includes("busy"), offer(piece).reason);
        }
    }

    function test_an_engine_needs_its_crew() {
        prices.infos = {
            "catapult": {
                "crew_required": 4,
                "resource_costs": {},
                "build_time": 15
            }
        };
        show("builder", crew(["catapult"], {
                    "available_builders": 3
                }));
        verify(!offer("catapult").enabled);
        verify(offer("catapult").reason.includes("4"));
        show("builder", crew(["catapult"], {
                    "available_builders": 4
                }));
        verify(offer("catapult").enabled);
    }

    function test_a_band_for_hire_is_ordered_by_its_own_name() {
        show("mercenary_camp", {
                "hiring": {
                    "has_hiring": true,
                    "nation_id": "carthage",
                    "offers": [{
                            "key": "gauls/swordsman",
                            "unit_type": "swordsman",
                            "nation_id": "gauls",
                            "display_name": "Gallic Warband",
                            "resource_costs": {
                                "gold": 110
                            },
                            "available": true,
                            "upkeep_per_minute": 7
                        }, {
                            "key": "iberians/swordsman",
                            "unit_type": "swordsman",
                            "nation_id": "iberians",
                            "display_name": "Iberian Scutarii",
                            "resource_costs": {
                                "gold": 130
                            },
                            "available": false,
                            "blocked_reason": "Unavailable"
                        }]
                }
            });
        compare(keys(), ["gauls/swordsman", "iberians/swordsman"]);
        verify(offer("gauls/swordsman").tooltip.includes("7 gold a minute"));
        compare(offer("iberians/swordsman").reason, "Unavailable");
        book.take(offer("iberians/swordsman"));
        book.take(offer("gauls/swordsman"));
        compare(testCase.calls, ["recruit gauls/swordsman"]);
    }

    function market() {
        return {
            "market": {
                "has_marketplace": true,
                "nation_id": "roman_republic",
                "trade_quantity": 10,
                "buy_prices": {
                    "food": 10,
                    "wood": 12,
                    "stone": 15,
                    "iron": 20
                },
                "sell_prices": {
                    "food": 5,
                    "wood": 6,
                    "stone": 8,
                    "iron": 12
                }
            }
        };
    }

    function test_the_market_buys_and_sells_what_can_be_paid() {
        treasury.resources = {
            "food": 600,
            "wood": 5,
            "stone": 600,
            "iron": 300,
            "gold": 14
        };
        show("marketplace", market());
        compare(book.offers.length, 8);
        book.take(offer("buy_wood"));
        book.take(offer("sell_iron"));
        verify(!offer("sell_wood").enabled, "five wood cannot fill a lot of ten");
        book.take(offer("sell_wood"));
        verify(!offer("buy_iron").enabled);
        book.take(offer("buy_iron"));
        compare(testCase.calls, ["buy wood", "sell iron"]);
    }

    function test_goods_go_to_and_come_from_the_chosen_ally() {
        show("marketplace", market());
        compare(offer("allies"), null, "nobody to trade with");
        town.allies = [{
                "owner_id": 3,
                "name": "Hanno",
                "is_ai": true
            }, {
                "owner_id": 4,
                "name": "Mago",
                "is_ai": true
            }];
        book.selection_tick++;
        book.take(offer("allies"));
        compare(offer("exchange_ally").label, "Hanno");
        book.take(offer("exchange_ally"));
        compare(offer("exchange_ally").label, "Mago");
        book.take(offer("exchange_amount"));
        book.take(offer("exchange_send"));
        book.take(offer("exchange_request"));
        compare(testCase.calls, ["send 4 gold 100", "request 4 gold 100"]);
        treasury.resources = {
            "gold": 60
        };
        verify(!offer("exchange_send").enabled, "sixty gold cannot make a gift of a hundred");
        book.take(offer("exchange_done"));
        verify(offer("buy_food") !== null);
        book.take(offer("allies"));
        show("", {});
        verify(!book.exchanging, "the exchange is over when the market is left");
    }

    // A thing without its picture would leave a bare stone on the wall.
    function test_every_offer_has_its_picture_data() {
        return ["roman_republic", "carthage"].map(nation => ({
                        "tag": nation,
                        "nation": nation
                    }));
    }

    function test_every_offer_has_its_picture(data) {
        const others = data.nation === "carthage" ? ["fabrica", "castra"] : ["mercenary_camp", "elephant_stables"];
        const items = Array.from(placementCatalogItems).filter(type => !others.includes(type));
        verify(items.length > 0, "the packaged placement catalogue is missing");
        const asked = {
            "barracks": barracks({
                    "nation_id": data.nation
                }),
            "temple": temple({
                    "nation_id": data.nation
                }),
            "builder": crew(items, {
                    "nation_id": data.nation
                }),
            "marketplace": market()
        };
        for (const type in asked) {
            show(type, asked[type]);
            verify(book.offers.length > 0, type);
            if (type === "builder")
                compare(book.offers.map(entry => entry.key).sort(), items.sort());
            for (const entry of book.offers) {
                const art = createTemporaryObject(pictureComponent, testCase, {
                        "source": WallStyle.picture(entry.group + "/" + entry.picture + (entry.pieces ? "_" + entry.pieces : ""), data.nation, false)
                    });
                tryVerify(() => art.status !== Image.Loading);
                compare(art.status, Image.Ready, entry.key + " has no picture at " + art.source);
            }
        }
    }

    Component {
        id: pictureComponent

        Image {
        }
    }
}
