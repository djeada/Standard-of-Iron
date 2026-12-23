# How Troops Find Their Way

Click a hilltop on the far side of a river, and two hundred men have to find the
bridge, file across it, climb by the ramp rather than the cliff, and arrive in
the shape they left in. At the same moment they must not walk through each
other, stall behind a friend, or slide into a wall when a crowd presses on them.
On a city map this happens for thousands of bodies every tick.

The design splits the problem in two and keeps the halves apart:

- **The navigation grid** answers one question: _can this patch of ground be
  crossed?_ It knows terrain, buildings, gates, bridges and resources. It knows
  nothing about units.
- **The movement pipeline** moves bodies along the routes the grid allows. It
  keeps them from overlapping, keeps them out of the scenery, and notices when
  one has stopped getting anywhere.

## The grid

`Game::Systems::Pathfinding` keeps a flat array with one byte per cell. Each
cell says what the ground is: `Walkable`, `Blocked`, `Forest`, or the kind of
resource standing there (`Tree`, `Boulder`, `IronOre`). Resource cells are
blocked but named, because the gather cursor needs to know it is pointing at a
tree.

Units move in continuous world space; the grid is integer cells.
`CommandService` owns the conversion, and gameplay code asks its shared queries
rather than rounding coordinates by hand.

Every cell is composed by one function, `Pathfinding::update_region`, in a fixed
order where each layer may overrule the ones before it:

```text
1. everything starts walkable
2. terrain: mountains and slopes block, rivers block except at fords
3. harvestable resources
4. finished building footprints
5. doorways: gates, and the gaps a wall network leaves
6. map crossings: bridge decks and hill entrances
```

Two rules stop a later layer from quietly deleting an earlier one. A doorway
reopens only the structure it belongs to: a gate never punches through the wall
beside it. A map crossing beats terrain (that is the point of a bridge) but
never a building standing on it.

Anything that needs to agree with the grid about where a rectangle _is_ goes
through `Pathfinding::cells_covering`: footprints, doorways, crossings, gate
blockers. It returns the cells a rectangle covers by area, not every cell it
grazes, so footprints never grow by a cell depending on which code asked.

The grid is rebuilt only where something changed. A finished building, a
felled tree or a gate swinging shut marks a dirty rectangle, and only that
rectangle is recomposed. On an 800×800 map a full rebuild is 640,000 cells.
When a gate used to trigger one, it cost a 934 ms frame.

### Forests are for light troops

Open ground inside an authored forest is `Forest`, the one cell whose
walkability depends on who is asking. Light troops (archers, slingers, velites,
healers, builders, civilians, commanders, the undead and wildlife) may walk in.
Heavy troops (swordsmen, spearmen, cavalry, elephants, siege engines) must go
round. `Game::Units::can_enter_forest` is the single list, and the answer is
stamped on each unit when it spawns.

### Hills are climbed by their entrances

A hill is a plateau with slopes around it. Slope cells are blocked, and
authored entrance cells are forced open, so troops climb by the ramps. Squad
centres always obeyed that, but individual soldiers once spilled over rims, so
now everything that moves a body (formation slots, crowd pushes, escapes,
knockback) refuses to land it on a slope. A* also charges extra for climbing, so
given two routes of similar length, troops take the flatter one.

### Rivers, bridges and fords

Rivers block, except at authored bridges and fords. The blocked band is as wide
as the water _drawn on screen_, including its meander, rather than the
authored half-width, which used to leave walkable ground under visible water.
Bridge decks are forced back to walkable at the end of the composition. Paths
that cross a bridge or a hill entrance keep their waypoints cell by cell across
the portal, so troops line up with the deck instead of clipping its rails.

## Enemies are not empty ground

The grid has no idea where anybody is standing, and that is deliberate. A
troop is an entity with an owner, health and a position; writing it into the
grid would mean rebuilding the grid every tick, and every moving body would
block every other route. So the grid says what the ground allows, the world
says who is on it, and the visibility grid says who can see it. Three questions,
three systems.

## A*

Paths are found by A* on the grid with eight-way movement:

```text
straight step   10
diagonal step   14   (a diagonal really is longer)
+1  entering a cell that touches anything blocked
+1  turning instead of carrying straight on
+   climbing, and wading through a ford
```

The heuristic is octile distance, the exact cost of the cheapest unobstructed
route, so the search stays admissible. Charging diagonals like straight steps
makes every sideways detour free, and the search wanders; Manhattan distance
overestimates diagonals and turns A* into a greedy walk. The two `+1`s are
tie-breakers worth a tenth of a step: they prefer routes that keep clear of
walls and go straight, without ever refusing a tight gap.

A diagonal step may not squeeze between two blocked corners. A wall drawn on the
diagonal, one cell thick, only holds if nothing is willing to slip through a
corner, and the Arena scenario `path_diagonal_wall_seal` checks exactly that.

The search does not inflate obstacles by unit size. A formation can be ten
metres wide, but it routes as if it were one man (0.34 m), so a one-cell bridge
or a narrow street is passable. The formation compresses to get through and
spreads out again afterwards. Routing with the full width once made every goal
near a wall or a tree look unreachable, and on a 1,000-unit benchmark that meant
0.22 A* searches per unit per tick. With the one-man rule it is 0.004.

Some smaller rules keep it fast:

- **Unreachable goals are caught before the search.** Every cell carries a
  region label. A goal in another region (inside a sealed fortress, on an island)
  is moved to the nearest reachable cell first, so the search is directed
  instead of flooding the map. A shut gate seals its region for this purpose. For
  the question "can the enemy reach us?" it does not, because otherwise nobody
  would ever march on a gate.
- **A gate is a door to its own side.** A route for men on a walk leads through
  the gates that open for them, shut or not. Men running after an enemy get no
  such door, or a garrison would pour out behind every scout.
- **Searches reuse their memory.** Closed flags, costs and parents live in
  generation-stamped arrays, so a new search does not clear anything.
- **Partial results are cached**, and a chasing unit that re-issues its move
  every few ticks keeps the route it has while it is still good.

### Paths are pulled taut

A grid path is a staircase: a goal 27° off-axis comes back as diagonal cells,
then straight cells, then diagonals again. Followed cell by cell, a column of
twenty horses swung 45° one way and back about once a second. Before a path is
handed to movement it is _string-pulled_: from the unit's position, the next
waypoint is advanced as long as the straight line to it stays walkable, and only
the last reachable one is kept. On a 1,000-unit battle this took the cavalry
from up to eight sharp heading reversals per approach down to the two or three
the trees actually force.

The first leg can lead away from the destination when the only way out is
a ramp or a gate behind the unit. The planner keeps that detour until the
follower finds a walkable shortcut.

## Moving a group

A group order plans one shared corridor when its members start and finish in
the same regions, instead of one A* each. Every member then follows the
corridor in its own _lane_, offset sideways by its place in the formation, and
peels off to its own slot at the exit. The lane offset is measured across the
direction of the whole march, from the group's centre at the start to its
centre at the destination. Measuring it across the corridor's last leg once
flattened a broad line into single file whenever the route ended by turning
along the line. In a narrow street the lanes fold towards the centreline, and
they open again once the street widens. Members that cannot share (a different
start region, a sealed pocket) get their own search through a bounded queue,
serviced a few per tick.

An order onto ground nobody can stand on (a slope, a wall, water) is first
moved to standable ground on the unit's own side, the same way for a single
order and for every member of a group.

### Places are found on arrival

A company is sent to a _spot_. The order holds nothing else, and on the march
everybody walks towards a forecast of where his place would be.
`CompanyArrivalSystem` settles who stands where when the first of them come near
(8 m, and more for a bigger company). By then the ground is what they really
find: somebody may have taken part of it, a wall may have fallen. Places used to
be chosen at the click, and whoever did not fit inside a town wall was sent to
the grass outside it, the nearest free ground on the map.

Near means near _on foot_. `GroundAround` walks outwards from the spot and hands
out ground in the order one gets to it. What lies over a wall, a river or a cliff
is far away however close it looks, and the far side of a gateway, open or shut,
comes after everything on this side. A company too big for its ground stands
closer, down to half its usual room, before anybody is left on the other side.

One troop alone goes exactly where it is sent, whoever stands there.

### An order lasts until somebody gets there

Only arriving or another order ends an order. A fight interrupts it: whoever was
caught up in one, or was held in a melee when the order came, goes on once it is
over (`OrderResumeSystem`).

A route that cannot reach the spot ends as near as it can, and the troop keeps
in mind where it was sent. When something gives way (a gate broken, a tree
felled), everybody who fell short gets a new route, the nearest first and a few
per tick.

How the formation itself is shaped, fitted to the ground and kept together on
the march is in [FORMATION_ARCHITECTURE.md](FORMATION_ARCHITECTURE.md).

## Keeping bodies apart

Since the grid ignores units, two stages beside it keep bodies out of each
other. The movement pipeline runs, every tick: **route following → avoidance →
motor → contact → formation layout**.

**Avoidance** (`LocalAvoidanceSystem`) moves nothing; it only decides how fast a
body may go and which way it leans. It is one stateless rule. A friend in your
lane ahead makes you lean towards the side it is not on. Head-on, both lean to
their own right and pass. A friend walking the same way is followed at its pace
when the gap is about to close. Four bounds keep it honest:

- **A friend is never a wall.** A standing friend never slows you; you lean
  round it or walk through it, and an idle friend steps aside. Only terrain can
  stop a body behind a friend. The game's rule: troops never block other troops.
- **When two bodies converge, one goes first**, the one with the lower id.
- **Traffic rules are for your own side.** An enemy is something to fight, not
  to give way to; giving way let bodies slide through the line they were meant
  to meet.
- **The lane is the two bodies**, not their formations' envelopes. Reacting to
  a squad's whole width made men brake for things they would never touch.

**Contact** (`BodyContactSystem`) is the only authority on overlap. Two
overlapping bodies on the move are pushed apart by half the overlap each. A body
that is anchored (a rank holding, a builder at work, a duellist in a melee lock)
takes no push, and the mover goes round it. A moving body's correction is taken
sideways, never along its travel, so contact can nudge it aside but never brake
it; otherwise a body dead ahead cancels the step every tick, and the pair stands
still in a way that looks exactly like terrain. Every push is checked against the
ground first, so a crowd can never shove anyone into a wall or off a bridge.

Neither stage keeps its own spatial structure; both query the one
`WorldSpatialIndex` over units.

The **motor** integrates velocity towards the steered target. Because every
body uses the same motor, a body's radius, passability and facade rules come
from one place, `body_profile_for()`. The commander you steer by hand is a body
like any other. Your keys replace the route follower, and what is drawn replaces
the cells (see [The commander on foot](#the-commander-on-foot)); anything else
that differs between the two modes is a bug.

### Melee holds its ground

Melee lock is a combat rule, not a movement state: a soldier locked in a duel
does not walk until the fight lets him go. `CommandService::move_unit()` only
notes where he was sent, and the movement system keeps his facing on his
opponent. See
[COMBAT_SYSTEM.md](COMBAT_SYSTEM.md).

## When a unit gets stuck

### Standing on invalid ground

A building can finish on top of a troop, or a bridge can disappear under one.
The movement gate suspends route following while the **motor** corrects the
position. An idle unit stays idle and an ordered unit keeps the player's
objective. Once clear, the follower plans from the new position. A planned
escape from a sealed pocket can still cross building cells. Direct control,
wall walking and raft riding keep their own movement rules.

The motor checks the nearest standable cell for this body each tick, using
grid order to break ties. It excludes routes through a closed gate or from
land across unwalkable terrain. The troop moves towards the exit at its
normal speed. Every second the motor checks whether the root got at least
one centimetre closer. Steady progress allows a long walk out of a large
footprint.

Only a failed window permits a snap, and only within 8 m. Recent damage or
an enemy within 4 m of the correction path rules it out. After the first
window even an immobile unit can be eased out at 0.5 m/s. If no safe cell
exists the motor retries once per second. A snap publishes `InvalidCellEjectedEvent`
with the unit and both positions and marks the movement trace
`InvalidCellEjection`. It adds no walking distance.

### Following a blocked route

A step counts against the retry budget when the motor tries to move a body
on an active route and contact rejects the whole step. A partial slide, an
idle tick, a new order, a new route or reaching the next waypoint clears
the streak. The motor reports the result. Only `ObjectiveStall` decides when
to change the route.

Twelve consecutive reverts advance the existing recovery ladder by one
rung. A unit that moves but makes too little progress along its route climbs
the same ladder on the ordinary clock.

1. **Replan** after 1.5 seconds. For a blocked turn, first try a later
   waypoint with a clear approach and keep the remaining formation lane.
   Otherwise plan again to the requested objective.
2. **Sidestep** after 4 seconds. Try a clear step to either side and resume
   the order from there. A troop queued behind friends keeps its place.
3. **Abandon** after 12 seconds. Report an unreachable objective once.
   Waiting for traffic alone cannot abandon an order.

A replan preserves the time already spent pinned. Real route progress resets
the ladder. A moving formation slot can stay the same distance ahead for an
entire march. For these slots the motor projects the accepted step onto the
route direction. Stall recovery and movement traces use that same measurement.
The separate one-second displacement sample feeds diagnostics and the AI.
Formation width and compression still belong to traversal layout.

### Showing movement

The walking and running states require accepted motion and a translating
root in the current simulation tick. A chase order, builder target or stale
velocity cannot animate a stationary body. The directly controlled commander
uses the displacement accepted by the commander motor, which can run before
the world records its initial pose.

The headless recovery, tight-gap and motion presentation tests cover these
rules. The eleven `stuck_*` Arena scenarios include a blocked spawn, a house
placed across an active march, a sealed objective and a narrow gate.

## The commander on foot

The grid is sized for formations: whole cells are blocked around buildings,
trees and boulders so a marching block keeps clear of them. A commander you
control directly is one person, so `CommanderControlController` moves a body
instead of following a path, and that body does not ask the grid. Its
`BodyProfile` carries the height of his feet, and `Walkability` then answers from
`LedGround`: the shapes that are drawn and how high they stand.

- Anything up to 0.45 m above his feet is a step, so a jump clears what a walk
  cannot. Low stones and bridge rails hold him up once he is on them.
- Going down is never refused. Going up stops at a grade of 2 on hills and 1 on
  mountains.
- Water stops him where it is deep, measured from the bank that is drawn.

A step into something is pushed back out along its face, so he slides along a
wall at any angle. Met nearly head on, anything he could pass within 1.2 m to
either side he goes around. Wagons, siege engines, the carcass of a fallen
elephant and the boulders stacked over a ramp come from `rigid_bodies.h`, which
the camera and the bow ask too. Only the commander meets a standing siege engine
this way; men in ranks still walk through one. A lunge at an engine stops at its
side. A falling elephant shoves him clear of where its body comes to lie.
`rpg_obstacle_slide` and `rpg_close_quarters` in the Arena hold this behaviour in
place.

### Traversing ledges in RPG mode

`JumpPressed` is one takeoff request. `JumpHeld` keeps the hands reaching
and allows a new vault, climb or gap jump when the terrain calls for it.
Neither replay nor key repeat creates extra presses. Older recordings only
set the press bit. Only a directly controlled commander gets these moves.

`commander_jump.cpp` uses the approach velocity and the normal flight
integrator to check a gap as the commander reaches the edge. A held jump
needs an unobstructed arc to a stable landing within 0.90 m below takeoff.
It never snaps the player onto a target. Steering and collision still run
through the motor. Walking off a lip gives 0.12 seconds of late takeoff.
The existing 0.20 second movement buffer also covers the end of a pull-up.

`commander_traversal.cpp` checks the landing against `LedGround`, gates and
rigid bodies. It can vault narrow cover up to 1.20 m high, scramble onto a
shelf, climb a parapet or pull up to a roof. A standing climb can rise
3.35 m. A running approach gives 20% more launch speed and a wall step
up to 3.95 m. A mid-air catch reaches 1.45 m above the feet, or 2.95 m
during a rising running approach. Holding Jump extends the catch past the
apex until the downward speed exceeds the standing jump's launch speed.

Homes, tenements, dock sheds and porticos share their roof profiles with
the renderer, camera and bow. Cart loads, canvas covers and broken walls
provide flat footholds at their drawn heights. Narrow columns stay solid.
Small details such as chimneys have no separate foothold.

A climb costs the usual jump plus 8 stamina per metre of ascent. Catching
a ledge in flight only charges for the remaining climb. Dodge releases a
grip before the feet cross the lip. Stagger or loss of support can also
break the climb. Steering away and pressing Jump during a high climb spends
one jump to spring away. Low vaults preserve speed while moving forward.

The temporary `CommanderClimbComponent` records one crossing. It disappears
on release or landing. The ordinary foot offset carries roof height and the
existing wall walker carries deck height. No building changes its grid
passability. Releasing control on a roof uses the same ground recovery as
other obstructed positions, then the commander drops to street level.

## Changing movement safely

- Ask `CommandService`'s shared queries; do not re-derive terrain or grid
  answers.
- Never write units into the grid.
- A new blocker needs a cell value, a place in the composition order, a dirty
  rectangle whenever it appears or disappears, and a test that it blocks and
  clears.
- Any fix for "a unit never arrives" needs a scenario test with a time budget.
- Measure before claiming a navigation cost changed: `arena --profile` and
  `sim_benchmark` print per-tick counters (searches, cells expanded, cache hits,
  dirty cells rebuilt).

| File                                              | Owns                                                       |
| ------------------------------------------------- | ---------------------------------------------------------- |
| `game/systems/navigation/pathfinding*.{h,cpp}`    | the grid, its composition, A*, regions                     |
| `game/systems/movement/command_service.*`         | order entry, shared walkability queries                    |
| `game/systems/movement/`                          | route following, avoidance, motor, contact, stall recovery |
| `game/systems/movement/movement_orders_group.cpp` | group corridors and lanes                                  |
| `game/systems/navigation/wall_walk_orders.cpp`    | boarding walls by stair and ladder                         |
