# The economy

A Roman barracks has plenty of wood and iron, and the town has just brought
in a harvest. Why is the order for another unit of swordsmen still greyed
out?

Food belongs to the player. Reserve belongs to a recruiting building.
Between the two is a civilian who has to walk from a home to the barracks.
Following that journey explains both the economy and several ways a town
can run short of recruits.

## From field to legion

A [farm](../game/systems/economy/farm_system.cpp) normally takes 60 seconds
to ripen. It stays ripe until a builder harvests it. The
[construction catalogue](../assets/data/construction/catalog.json) gives
the grain harvest a base work time of 20 seconds. The
[harvest rules](../game/systems/harvest_yields.h) give it a yield of
60 food. These are separate settings. Shortening the work time leaves the
growth cycle and the amount per load unchanged.

The [base civilian profile](../assets/data/troops/base.json) costs 20 food
and takes 32 seconds to train. A single harvest therefore pays the food
cost of three civilians. A [home](../game/systems/home_system.cpp) also
needs household capacity and time to raise them. A home can normally raise
six civilians over its lifetime.

When automatic reporting is enabled, the
[reporting system](../game/systems/economy/civilian_reporting_system.cpp)
checks which barracks have room, accounts for civilians already on the way
and sends an available civilian to the nearest suitable gate. A civilian
following a player order or attacking a target is busy.

The [delivery system](../game/systems/economy/civilian_delivery_system.cpp)
checks ownership, health and capacity again on arrival. A successful
delivery removes the civilian from the world and adds 18 reserve for
[Rome](../assets/data/nations/roman_republic.json) or 12 for
[Carthage](../assets/data/nations/carthage.json). If the building has
changed hands or filled up, the civilian keeps their place in the world
and loses the delivery assignment.

There is a subtle difference between planning a trip and completing it.
Automatic reporting counts space in blocks of
[18](../game/systems/recruitment_rules.h) for both nations. A Carthaginian
barracks with 12 free places can accept a delivery of 12, but those places
alone will not trigger another automatic trip.

For the Roman swordsmen in the opening example, one successful delivery
covers the entire squad of 18. The base equipment bill is 10 wood and
20 iron before discounts. [`quote_recruit`](../game/systems/economy/nation_recruitment.cpp)
calculates the price and requirements for the player's nation. The
recruitment cost and the weight a unit contributes to the army cap are
separate values.

## Where the harvest goes

A crew carries its load in `ResourceCarryComponent`. The usual drop point
is the yard of a friendly barracks, castra or mercenary camp. A short
route from the work site to the yard can matter as much as the work time.

One tree yields 80 wood. A stone load brings 35 stone, an ore load 45 iron
and a sheep 35 food. Grain and sheep both feed the same stockpile, but the
product ID determines which yield to use. Check `harvest_product_yield`
when changing either one.

If a depot falls during a trip, the
[delivery system](../game/systems/economy/resource_delivery_system.cpp)
searches for another one. It credits the load directly if no depot remains.
For a blocked approach it first relaxes the arrival condition near the
yard, then credits the load after [75 seconds](../game/systems/resource_stockpile.h)
if the crew still cannot unload. A normal yard delivery also emits the
[`economy.income` cue](AUDIO_SYSTEM.md).

Several crews can work on one building. For gathering, crews spread out
over nearby nodes of the same kind. A standing order keeps a crew working
around the original site, and Auto Gather can assign an idle crew. Hold
Shift when placing buildings to queue construction. A crew can return to
gathering once its building is complete.

## Growing a settlement

Rome gains a levy every two minutes. Each barracks counts friendly homes
within 40 m and gains five reserve per home, up to its capacity. With
three homes in range and room for everyone, that is 15 additional recruits
even if nobody walked through the gate during that interval.

A philosopher recruited at a temple can research Housing or Masonry.
Each [project](../game/systems/economy/building_research.cpp) takes
30 seconds. Progress belongs to the player, so another philosopher can
resume a project if the first dies. Each player can have two philosophers,
including those in training or queued. Two philosophers can work on
different projects at once. Healers have a separate limit.

Housing increases lifetime capacity from six civilians to nine. An existing
home that has already raised six can raise three more. Masonry adds 25%
maximum health to buildings other than homes while preserving their
remaining health fraction. A wall at 400 of 800 health becomes a wall at
500 of 1,000. Both upgrades also apply to new construction.

## Markets, gates and gold

The [nation economy system](../game/systems/economy/nation_economy_system.cpp)
pays trade income and gate tolls before charging upkeep each minute.

A Carthaginian marketplace earns 30 gold per minute plus five for each
friendly farm within 40 m. With four farms it earns 50. Each market counts
its own neighbours, so the same farm can benefit two markets. Up to three
markets earn trade income, selected in entity ID order.

For either nation, each of the first four standing gates brings in six
gold per minute. A wall segment costs six wood, a gate costs 20 wood and a
defence tower costs 35 wood and 35 stone. A [marketplace](../game/systems/economy/marketplace_system.cpp)
can exchange gold for scarce materials or handle requests between allies.
A single tribute is limited to 500 units of a resource.

A [cursed gold vein](../game/systems/cursed_gold_vein_system.h) pays its
owner 25 gold every 30 seconds. On the same tick, the owner's troops
within 9 m each lose 10 health. Move the garrison back after capture.

## Reading the economy in the interface

If the HUD and a production button seem to disagree, first compare the
scope of the two numbers. The HUD can show a town's total resources
while a particular barracks lacks reserve. A unit already in the field
counts toward manpower.

[EconomyOverview](../app/economy/economy_overview.cpp) combines the
construction catalogue, troop profiles, yields and current world state.
[EconomyViewModel](../app/viewmodels/economy_view_model.cpp) exposes
resources, help and coaching to QML and signals changes to each separately.

- [StateBook.qml](../ui/qml/StateBook.qml) reads `game.economy.resources`. A zero
  balance can still be relevant when a resource can be gathered, spent or
  required by a mission.
- [EconomyHelpPanel.qml](../ui/qml/EconomyHelpPanel.qml) lists sources,
  costs and prerequisites using the terms in
  [EconomyGuide.qml](../ui/qml/EconomyGuide.qml).
- [EconomyCoach.qml](../ui/qml/EconomyCoach.qml) tracks gathering, building,
  recruitment and upkeep from the state of the settlement.

The field hands, market shoppers and lights in the windows belong to
presentation. To count workers, inspect the simulation entities. A figure
tending wheat in the renderer can be there purely to bring the farm to life.
