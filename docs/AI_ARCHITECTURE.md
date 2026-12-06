# The Computer Opponent

The computer opponent builds a town, raises an army, scouts, attacks, defends
its walls and asks its allies for help. It does all of that with the same orders
you have, on information it is entitled to, and without ever touching the live
game from its own threads. This document explains how it thinks.

## One decision round

Each computer-controlled owner has its own AI. A decision round goes like this:

```text
simulation thread                  AI worker thread
─────────────────                  ────────────────
build an AISnapshot ──────────────► reason: strategy, behaviours, claims
                                     │
apply on the due tick ◄──── typed AI commands, filtered and arbitrated
   │
CommandQueue (the same door your orders use)
```

**The snapshot is the boundary.** The simulation thread builds a compact,
immutable `AISnapshot`: the AI's own forces and buildings, the enemies it can
see, what it remembers, its economy, objectives and terrain facts. The worker
reasons from that alone and never walks the live world. Persistent memory (its
current plan, timers, assignments, bases, threats) lives in `AIContext`, which
survives between rounds and is saved with the match.

**Timing is part of the result.** Each job carries the tick its decisions are
due on. If the worker is late, the simulation waits for it rather than applying
the result a tick later, so the same match plays out the same way on a fast or a
slow machine, and replays hold.

**The AI cannot cheat with orders.** Its decisions become ordinary typed
commands and go through the same validation as yours. If a building cannot be
placed, or a unit cannot reach its slot, the AI hears "no" like anyone else.

### What it knows

An opponent plans against what it has _seen_. `visible_enemies` is what is in
sight right now. `strategic_objectives` is every enemy building and commander it
has ever had something near, remembered at the last place it saw them and
forgotten the moment they stop existing. Allies share vision: an ally's units are
vision sources in the snapshot. On a large map that means an army may know of no
enemy at all. Rather than wait, a ready attack wave with no known target goes
looking for one; before that, two AI armies on a historical battle map once stood
a field apart for 25 minutes without a blow.

## Strategy, posture, personality

Several layers of configuration shape an opponent, each adjusting the one
before:

- **Strategy** sets the broad plan and macro targets: `balanced`, `aggressive`,
  `defensive`, `expansionist`, `economic`, `harasser`, `rusher`, or
  `sepulcher_defense` for holding undead ground.
- **Posture** says whether it is a field army or a garrison. A _field_ AI attacks
  and expands. A _garrison_ AI defends its holdings, keeps its economy and
  answers local contacts, but does not march out on campaigns of its own. Mission
  waves can still attack on its behalf.
- **Personality** (aggression, defence, harassment) biases the strategy without
  replacing it.
- **Commander doctrine** (`assets/data/ai/doctrines.json`) tunes recruitment
  mix, town plan, wave size and timing, target priorities and garrison share for
  each historical commander, so Fabius plays differently from Hannibal.
- **Difficulty** (below) changes what the opponent starts with, not how it
  thinks.

Broad strategic states (`Idle`, `Gathering`, `Attacking`, `Defending`,
`Retreating`, `Expanding`) are chosen from these together with the threat
picture and the readiness of the army.

## Behaviours and who owns a unit

The AI is built from behaviour modules rather than one big update: retreat, base
defence, mission assault waves, production, construction, commander handling,
expansion, local engagement, muster, attack, harassment, garrison, ramparts,
stall recovery. Several may want the same soldier, so every order is a _claim_
with a priority, and `AICommandFilter` gives movement to the highest claim. Two
behaviours pulling the same troop back and forth was one of the classic AI
failures, and every behaviour now claims explicitly what it moves.

The army is partitioned rather than treated as one pool:

- **The main force** gathers at a muster station and attacks.
- **Garrison and reserve** stay home, so defence does not vanish the moment the
  AI has enough troops for an offensive. Real threats to the base can call them
  up.
- **Harass detachments** raid, sized by strategy and personality, and come home
  when the base is threatened.
- **Mission assault waves** belong to their own behaviour and attack on the
  mission's schedule regardless of the owner's posture, so a scenario can keep an
  opponent defensive while its reinforcements march on you.
- **The commander** is handled on its own. It stays near its army, uses its
  abilities, and steps away from danger, except that it accepts a duel from a
  commander you are controlling in person if it is healthy and alone with you.

### Attack waves

A strategic attack is a committed **wave**. Once assembled, its members are
latched rather than re-picked from whoever looks idle each round. A wave admits
reinforcements only near its front, so recruits standing at home cannot keep a
spent wave alive on paper, but it calls up idle troops left at the muster when it
needs them. A wave that has neither gained 4 m on its target nor had a member
fighting for three minutes is called off and regroups. Waves that stood stuck
outside a gate for the rest of a match were a real failure before that rule.
Musters and attacks use the same formation planner as the player (see
[FORMATION_ARCHITECTURE.md](FORMATION_ARCHITECTURE.md)); slots that do not fit
are simply not ordered.

A unit going nowhere counts as idle rather than busy, so the opponent gives it
something else to do instead of leaving it out of the war (see the stall clocks
in [PATHFINDING_ARCHITECTURE.md](PATHFINDING_ARCHITECTURE.md)).

### Defending a walled town

A garrison AI with at least eight wall segments has a **ward**: the box around
its walls plus a six-metre apron outside. Its defence follows from that:

- Soldiers are leashed to the ward. With no enemy inside, defenders hold their
  formation rather than marching to the nearest enemy anywhere on the map.
- The infantry holds the town. The moment an enemy fighter stands inside the
  walls, every company counterattacks the nearest intruder. An enemy siege engine
  close to the wall with little escort draws a sally of three companies.
  Otherwise each company returns to its post.
- Archers man the wall walk once a stair or ladder reaches it.
- Builders forage only near the base and otherwise repair, so they do not walk
  out of the gate to chop timber under the enemy's nose.

### Building and the economy

Each opponent follows a **town plan** (`assets/data/ai/town_plans.json`): an
ordered layout of buildings, walls, gates and towers in local coordinates,
turned to face the enemy and placed through the ordinary construction rules. A
building that cannot be placed is deferred for a minute and the plan moves on,
rather than blocking the whole build order. `AIBaseManager` groups buildings into
persistent bases (main, forward, production, defensive) that keep their role and
threat history as buildings come and go.

Homes are the only way to refill a barracks' reserve of men, so the plan keeps
building them. Farms feed the homes. When stone or timber runs out (on most maps
between minutes 10 and 25), the economy turns to gold. Cursed gold veins pay to
whoever holds them, and the marketplace turns gold into what the town lacks.
Expansion sites that fail placement are remembered and avoided for a while.

### Allies

An AI sees what its allies see and hears two calls from them: an allied barracks
under attack, and an ally fighting far from home. It answers with troops if it
can spare them. Allies also trade through the marketplace: a request for
resources is answered on the AI's next tick, and an ally without a marketplace
is asked to build one before it is sent supplies.

## Difficulty

Difficulty is one system for the campaign, standalone missions and skirmish, and
it changes what the enemy _has_, never how it fights:

| Preset | Enemy resources | Enemy starting troops | Scripted reinforcements |
| ------ | --------------- | --------------------- | ----------------------- |
| Easy   | 0.80×           | 0.80×                 | 0.75×                   |
| Normal | 1.00×           | 1.00×                 | 1.00×                   |
| Hard   | 1.50×           | 1.50×                 | 1.50×                   |
| Brutal | 2.00×           | 2.00×                 | 2.00×                   |

Damage, health, speed, unit costs, AI cadence and vision are deliberately not
scaled; a harder enemy is a bigger enemy, not a cheating one. Each category is
scaled exactly once from the authored baseline, every added troop must find
ground it can stand on, and a force that exists never rounds down to nothing.
`Game::Mission::resolve_difficulty()` is the only place the numbers live. A
mission author can exempt a set piece with `difficulty_scaling: false`. The
campaign's own "challenge" rating says how hard a mission is as written; it is a
separate number and never scales anything.

## Skirmish starting bases

In skirmish every seat chooses its starting **base** from the barracks the map
offers. Each base gets a readable name from its authored id. A player's camp
(starting troops and buildings) moves with the chosen base, any barracks they
were originally given becomes a neutral, capturable camp, and their army capacity
stays what the original start allowed. Every start is raised as a camp, not a
bare barracks, and every base must have room for fields so a household can be
fed. An unknown base choice falls back to the authored start.

## Watching it think

- `soi_headless` plays AI-against-AI duels: twenty game minutes in about fifteen
  seconds. `SOI_DUEL_NARRATE` prints what each side decided and why.
- `AIContext` records state, assignments, waves and bases for tests and traces,
  and the formation path has its own debug log.
- Simulation tests cover strategy parsing, state changes, command arbitration,
  perception, role separation and the defence rules. Headless duel tests check
  that both nations grow, fight and finish matches.
