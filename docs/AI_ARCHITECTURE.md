# The computer opponent

Hannibal has six companies at the muster point. His scouts have found an
enemy barracks across the river. Why is the army still waiting?

Six is the wave size in [Hannibal's doctrine](../assets/data/ai/doctrines.json).
The decision to cross depends on which companies can leave, how much health
they have and what the scouts saw near the barracks. Even after Hannibal
commits to an attack, a company may have to turn back to defend its own town.
The [river crossing test](#watching-it-think) lets you inspect the army's
strength, its estimate of the defence and the routes across the bridge.

## One decision round

Each computer-controlled player has a plan and a timer. The simulation owns
both. It can keep advancing while a worker considers the next orders because
the worker receives a snapshot of the battlefield and a copy of the plan.

1. [AISystem](../game/systems/ai_system.cpp) builds an `AISnapshot` for one
   player and copies that player's `AIContext` into a job. The default interval
   is 0.3 seconds of game time. Each player can have one job in flight.
2. On a [worker thread](../game/systems/ai_system/ai_worker.cpp),
   [AIReasoner](../game/systems/ai_system/ai_reasoner.cpp) updates the plan and
   checks the strategic state. [AIExecutor](../game/systems/ai_system/ai_executor.cpp)
   runs the eligible behaviours. The result contains the revised context and
   a list of proposed orders.
3. Back on the simulation thread, `AISystem::process_results()` waits until
   the scheduled update, adopts the revised plan and filters conflicting or
   repeated orders. [AICommandApplier](../game/systems/ai_system/ai_command_applier.cpp)
   checks that the units are still alive and belong to this player. It submits
   the surviving orders through `Game::Command::submit` with source `AI`.

The [decision delay](../game/systems/ai_system.h) is six `AISystem` updates.
The simulation holds early results and waits for late ones. This keeps
thread scheduling from deciding which tick receives the order. Replays
and network guests follow the command log and skip this planning loop.

`AIContext` carries assignments, bases, threats and waves between decisions.
A save keeps a smaller set. See `AISystem::serialize_state()` for the
profile, strategic state, timers, marketplace requests and Iron Sepulcher
expeditions and cooldowns. Ordinary wave membership and tactical assignments
are transient.

### What the scouts remember

[AISnapshotBuilder](../game/systems/ai_system/ai_snapshot_builder.cpp) collects
vision sources from the player's forces and allies, then checks sight range
and forest concealment. Three kinds of information matter when planning an
attack.

- `visible_enemies` contains current contacts. A patrol that leaves sight
  disappears from this list.
- `strategic_objectives` keeps the last observed position and health of
  enemy buildings and commanders. A commander who leaves sight can still be
  a destination. The entry expires when the entity dies or ceases to be hostile.
- `AIContext::enemy_sightings` lets the wave planner estimate local resistance.
  A sighting of a field unit expires after 120 seconds, or sooner if a friendly
  unit comes within 10 m of its old position without seeing it again.

That distinction matters at the river. The barracks can remain a target long
after the last report of its defenders has expired. The
[scouting tests](../tests/systems/ai_scouted_intel_test.cpp) exercise what the
opponent can learn and retain.

## How an army decides to march

[Strategy](../game/systems/ai_system/ai_strategy.cpp) sets recruitment and
expansion targets. The available strategies are `balanced`, `aggressive`,
`defensive`, `expansionist`, `economic`, `harasser`, `rusher` and
`sepulcher_defense`. Personality adjusts aggression, defence and harassment.
A commander's doctrine can specify a town plan, preferred recruits, wave
size, target priorities and the share of the army that stays home.

Posture determines whether the army can launch a campaign of its own.
Hannibal uses `field`. Fabius uses `garrison`, so his forces answer local
threats and hold their ground. A mission can still send
[scripted assault waves](../game/systems/ai_system/behaviors/assault_behavior.cpp)
from a garrison. The AI can also run its economy while defending.

### Attack waves

[Force assignment](../game/systems/ai_system/ai_force_assignment.cpp) sets
aside troops for the garrison, reserve and raids. The main force gathers at
a muster point. [The wave planner](../game/systems/ai_system/ai_attack_wave.cpp)
checks readiness before comparing that force with possible targets.

For a required wave of six, four ready companies within the assembly radius
meet the 60% threshold. They have to hold it for two seconds. If assembly
takes too long, the planner can consider an understrength column, subject to
a minimum size. A levy due in less than 20 seconds can also delay departure
when the barracks is safe.

The planner sums the fraction of health remaining in each marching company.
Six companies at half health count as three. For each target it estimates the
defence from recent sightings within 40 m, half the weight of reinforcements
between 40 and 80 m, and known towers within 28 m. A full-health commander
counts for two on defence and a full-health tower for 1.5.

The planner tries targets in doctrine order, nearest first within each
category. A target qualifies when `strength >= commit_ratio * defence`.
With Hannibal's usual ratio of 1.05, a defence of five needs 5.25 strength.
Six healthy companies qualify. Six at half health wait if every known
target is too strong. If there are no known targets, the army can march
towards a scouting point instead.

Once a wave commits, it keeps its members between decisions. Recruits at
home can be called forward and join near the front. The wave resets its progress
timer when a member fights or the centre of the column gets more than 4 m
closer to its target than its previous best. After three minutes without
progress the planner releases the wave.
This lets the army regroup if it stalls outside a gate.

Scripted mission waves use the current assault flags and march orders in
the snapshot. A column walking along a river to reach a bridge can spend
time moving away from its goal. The column trusts the mover's stall report
and the route's reachability when deciding to breach a wall. A breach order
takes priority over a generic detour issued in the same round.

### Who gets to move a company

The strategic state can be `Idle`, `Gathering`, `Attacking`, `Defending`,
`Retreating` or `Expanding`. Several behaviours can still run in a single
round. Suppose the attack planner sends three companies across the bridge
and a higher-priority retreat order names one of them.

[AICommandFilter](../game/systems/ai_system/ai_command_filter.cpp) compares
`MoveUnits` and `AttackTarget` orders per unit. The retreat wins for that
company. The other two keep their original destinations. Equal priorities
keep the first order. The filter then suppresses repeated attacks on the
same target and moves to nearly the same point during a short cooldown.
Production and construction orders skip this arbitration.

Muster and attack orders use the [formation planner](FORMATION_ARCHITECTURE.md).
The [AI formation code](../game/systems/ai_system/ai_formation.cpp) omits
unusable slots. If a company has an order but makes no progress, check
[stall recovery](../game/systems/ai_system/ai_stall_recovery.cpp) and
[pathfinding](PATHFINDING_ARCHITECTURE.md).

When recovery gives up on an order, the company leaves the attack wave for
20 seconds. The mover can keep reporting the abandoned order until it starts
a new one. That report cannot extend the wait or cancel a fresh assignment.
A live order that stalls after the wait can receive another detour.

## Defending a walled town

With at least eight wall segments, the snapshot defines a ward around the
walls and a 6 m strip outside them. In garrison posture,
[GarrisonBehavior](../game/systems/ai_system/behaviors/garrison_behavior.cpp)
remembers the infantry's posts and checks for intruders first. If an enemy
gets inside, the infantry breaks off any sortie to counterattack. Outside
the walls, a lightly escorted siege engine can draw out up to three companies.
The remaining defenders cover a threatened breach or return to their posts.

Archers can man a wall walk once they have access by stair or ladder. Builders
stay near the base to forage and repair. The commander normally stays with
the army and withdraws from danger, but a healthy commander can accept a
[duel](COMBAT_SYSTEM.md#the-commander-in-person) with a lone player.

## Building and helping allies

A [town plan](../assets/data/ai/town_plans.json) places buildings, walls,
gates and towers in local coordinates. The builders orient the plan towards
the enemy and can skip blocked sites to keep construction moving.
[AIBaseManager](../game/systems/ai_system/ai_base_manager.cpp) groups buildings
into main, forward, production and defensive bases and tracks threats to each.

Farms feed households and households supply the barracks. When local timber
or stone runs out, the AI can hold gold veins and trade at the marketplace.
See [the economy](ECONOMY.md) for the supply chain.

Allies can ask for resources, help defending a barracks or support in the
field. The AI weighs the threat at home and the troops it can spare. If a
trade needs a marketplace, the AI can ask its ally to build one first.

## Difficulty

The player's [difficulty preset](../game/mission/difficulty_profile.cpp)
scales enemy resources, starting troops and scripted reinforcements from
their authored values. For example, on Easy a wave of eight arrives with
six troops. A positive force count rounds to at least one, and extra troops
still need somewhere to stand.

| Preset               | Resources | Starting troops | Reinforcements |
| -------------------- | --------: | --------------: | -------------: |
| Easy                 |     0.80× |           0.80× |          0.75× |
| Normal               |     1.00× |           1.00× |          1.00× |
| Hard                 |     1.50× |           1.50× |          1.50× |
| Brutal (`very_hard`) |     2.00× |           2.00× |          2.00× |

A mission can exempt a force with `"difficulty_scaling": false`. Allied
forces keep their authored strength. The campaign challenge rating describes
the mission as written.

The mission author can also set `difficulty` on an AI profile. That field
can change the decision interval and scouting distance.
[The preset tests](../tests/core/difficulty_presets_test.cpp) check that
changing the player's preset leaves the authored profile alone.

## Skirmish starting bases

Each player picks a starting barracks by its map ID. If the player changes
bases, the starting troops and buildings move to the chosen camp and the
old barracks becomes a neutral camp that anyone can capture. The player's
army capacity stays the same. A start needs room for fields to feed the
households. An unknown base ID falls back to the authored start.

## Watching it think

Build the [AI tests](../tests/README.md), then run this from the repository
root to watch two Hannibal armies contest a bridge.

```sh
SOI_DUEL_NARRATE=1 SOI_DUEL_WAVE=1 ./build/bin/ai_tests \
  --gtest_filter=AiDuelMatchTest.HannibalMirrorGetsItsArmyAcrossTheRiver
```

[The test](../tests/headless/ai_duel_match_test.cpp) reports both towns
each game minute. With `SOI_DUEL_WAVE` enabled, look for `declined 1` and
compare `strength` with `defence`. If the wave has committed, the lines
marked `W` show its members. Check `reach objective` and `bridge` for each.
A trailing `!` means the path query fell short. That separates a decision
to wait from a failure to find a route.
