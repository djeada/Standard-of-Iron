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
cell says what the ground is: `Walkable`, `Blocked`, `Forest`, `Occupied` by
something drawn, or the kind of resource standing there (`Tree`, `Boulder`,
`IronOre`). Resource cells are blocked but named, because the gather cursor needs
to know it is pointing at a tree.

Units move in continuous world space; the grid is integer cells.
`CommandService` owns the conversion, and gameplay code asks its shared queries
rather than rounding coordinates by hand.

Every cell is composed by one function, `Pathfinding::update_region`, in a fixed
order where each layer may overrule the ones before it:

```text
1. everything starts walkable
2. terrain: mountains and slopes block, rivers block except at fords
3. forests, which only light troops enter
4. finished building footprints, with a margin round them
5. doorways: gates, and the gaps a wall network leaves
6. map crossings: bridge decks and hill entrances
7. props: trees, boulders, ore, tents, carts
8. room: cells in which the drawn things leave no place for a man
9. gates that are shut
```

A doorway reopens only the structure it belongs to: a gate never punches through
the wall beside it. A map crossing beats terrain (that is the point of a bridge)
and the margin round a building, but never the building itself. Props come after
both, because whoever walks there meets them: when a boulder on a ramp was open
ground to the grid and solid to the body, a commander sent up that ramp walked
into the boulder and stayed there.

The room comes last because it looks at all of them together. Two tents 28 cm apart
each leave the ground between them open, and a rail takes the edge of a bridge.
`StandingRoom` knows the houses, the rails and the props as the boxes they are drawn
as, and the grid closes every cell in which a man finds no place among them. It also
closes each cell a rail runs through, even where a man would fit beside it: open cells
on both sides of a rail would make a road through it. The commander is stopped by the
same boxes, so nobody is led where he cannot walk.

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
Bridge decks are open ground whatever forest or margin reaches over them.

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

### One rule lays every road

A grid path is a staircase that scrapes along walls. `RouteCorridorPlanner` makes
a road of it. Every step is moved sideways until a company has its own width and a
little more on either side, or to the middle where there is less room than that.
What closes the ground a few steps ahead or behind counts as well, because a
company has depth. A tree or a boulder does not count: men walk round those.

Then the road is pulled taut. A place is left out as long as the straight line
past it stays within the room that was found there. A goal 27° off-axis comes
back from the grid as diagonal cells, then straight cells, then diagonals again,
and a column of twenty horses following them cell by cell swung 45° one way and
back about once a second.

Bridges, ramps, gateways and streets need no rule of their own. They had one: the
middle line of every bridge and ramp was kept in a second place, and each new road
began by stepping onto it. A commander who had just left a bridge was led back to
it and out again, for ever.

A road starts where the company stands and ends where it was sent, so it closes in
on its line over the first and the last few metres. The first leg can lead away
from the destination when the only way out is a ramp or a gate behind the unit.

## Moving a group

A group order plans one shared corridor when its members start and finish in
the same regions, instead of one A* each. Every member then follows the
corridor in its own _lane_, offset sideways by its place in the formation, and
peels off to its own slot at the exit. The lane offset is measured across the
direction of the whole march, from the group's centre at the start to its
centre at the destination. Measuring it across the corridor's last leg once
flattened a broad line into single file whenever the route ended by turning
along the line. In a narrow street the lanes fold towards the middle, and
they open again once the street widens. Members that cannot share (a different
start region, a sealed pocket) get their own search, a few of them per tick.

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

A troop has one road (`Route`) and one place it is sent to, both in its
`MovementComponent`. The road is its corners and how far along them the troop has
come. Everything else follows from the two: whether it is walking, where to, what is
left, and whether the road falls short of the order. The route follower, the save, the
AI and the trace all read them there, and nobody keeps a copy.

A road that cannot reach the spot ends as near as it can. When something gives way (a
gate broken, a tree felled), everybody who fell short gets a new road, the nearest
first and a few per tick.

How the formation itself is shaped, fitted to the ground and kept together on
the march is in [FORMATION_ARCHITECTURE.md](FORMATION_ARCHITECTURE.md).

## Keeping bodies apart

**Friends never block friends.** Two friendly companies that meet walk through one
another at the pace each would march alone, in the open, in a gate and through a
company at rest. It is their men who make way. So the pathfinder never has to know
about troops, and no unit waits, queues or plans again because of a friend.

The movement pipeline runs, every tick: **route following → avoidance → motor →
contact → formation layout**.

**Avoidance** (`LocalAvoidanceSystem`) is for whatever is drawn as one body: an
elephant, an engine, a wagon, a beast. It has no men to make way, so where there is
room it leans to the side on which a friend of its kind leaves more of it. Head-on,
both lean to their own right. Companies never lean, and nobody is slowed.

**Contact** (`BodyContactSystem`) keeps apart the bodies that must not pass: enemies,
and two friends that are both drawn as one body. Two that overlap on the move are
pushed apart by half the overlap each. A body that is anchored (a rank holding, a
builder at work, a duellist in a melee lock) takes no push, and the mover goes round
it. A moving body's correction is taken sideways, never along its travel, so contact
can nudge it aside but never brake it. Every push is checked against the ground first,
so a crowd can never shove anyone into a wall or off a bridge.

### Men make way

`walk_formation_slot()` gives every man the same rule. He looks one second ahead for
anybody he would walk into, his own rank included, and steps aside by what room will
be missing as they pass. The other does the same from his side. Two who come straight
at each other both go to their own right. When it is clear he comes back to his place.
In a fight nobody looks ahead: men only keep off those who stand too close.

`CrowdBoard` answers who is in the way, and is built so that thousands of men stay
cheap:

- Companies are asked before men. Each has a box round its men and the range of their
  speeds. Two companies meet only when the gap between the boxes can close within the
  second they look ahead, so an army that marches together, however tightly, hardly
  meets itself.
- The men lie in flat columns, company after company. A man is held against a whole
  company in one short loop.
- A company at rest is not walked at all until a friend beside it visibly moves.

The board is rebuilt every tick from where the men are. Nothing about a passage is
remembered between ticks or saved.

### What stands about

What a man meets that stands still is one of two things, and he is given the few of
each that stand near his company:

- An **obstacle** is walked round: a tree, a rock, a cart, a tent, a wagon, the stair up
  to a wall walk. Nobody's place lies in one. A file on the march leans aside before it
  gets there, and a man takes the corner when one stands between him and his place.
- A **wall** parts the ground: a house, a tower of a gate, a run of wall. His place stays
  on his company's side of it, and his step stops at the face and goes on along it.

Both are a `TurnedBox`, turned as it is drawn, and `box_walk.h` holds every rule about
getting past one. A `BoxField` finds those that stand near. The props keep one, the
building registry keeps another, and each is built again only when a prop or a building
changes. Wagons and stairs come and go while those stand, so `standing_grounds()` lists
them every tick. A company at rest is woken when something near it changes.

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
objective. Once clear, the follower plans from the new position. Troops on the
march who are walled in walk out through the building cells around them. Nobody
does that to get at an enemy. Direct control, wall walking and raft riding keep
their own movement rules.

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
   corner with a clear approach and keep the rest of the road.
   Otherwise plan again to the requested objective.
2. **Sidestep** after 4 seconds. Try a clear step to either side and resume
   the order from there.
3. **Abandon** after 12 seconds. Report an unreachable objective once.

A walk that needed help 24 times on one order is going round in circles and is
abandoned too. Its road always starts on open ground the troop can walk to: whoever
stands close beside a tent is not sent off from the tent's far side.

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

## On the walls

`wall_walk_geometry.h` says what a wall is made of: the crest, the boards behind it,
the solid stair and the towers of a gate, each a box with a bottom and a top. The
drawing, the grid, soldiers' feet, the camera, sight and the mouse all read those same
boxes, so nothing is drawn where nothing stands and nobody stands in what is drawn.

- `WallWalkNetwork` has one place to stand behind each piece of wall and joins the
  places a man can step between. It also decides where the stairs stand: one for every
  16 m of wall, and one at least for each walk that has room for it. It is laid anew
  only when a wall, a gate or a ladder comes or goes.
- A company bound for a wall gets one **way**: a line of spots in the world, up the
  stair, along the boards and down again. Its men follow one behind the other, and how
  far each has come is all that is kept.
- `WallWalkSystem` moves the companies along their ways, one company to a stair at a
  time. The others wait before it.
- A gate's towers are not part of any walk, so a walk ends beside them.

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

What hangs over the street, an awning, a bay or a balcony, is part of the same roof
profile (`BuildingRoof::hangings`), and so is the tiled roof over a Roman watchtower.
`town_layout.h` gives its measures to the renderer and to the registry alike. The
commander meets such a part at the height he is at: it stops his head from below and his
shoulder from the side, and it carries him when he comes down on it. It is never a face or
a ledge to climb, so he goes up the wall beside it. A building battered below 70 % health
is drawn without its hanging parts, and `BuildingRoof::battered` keeps them off the
profile until it is repaired. A gate's bridge is a floor above and a ceiling below in the same way. The treads of a wall
stair stand in the way from the side and catch whoever falls onto them, whoever owns the
wall.

A climb costs the usual jump plus 8 stamina per metre of ascent. Catching
a ledge in flight only charges for the remaining climb. Dodge releases a
grip before the feet cross the lip. Stagger or loss of support can also
break the climb. Steering away and pressing Jump during a high climb spends
one jump to spring away. Low vaults preserve speed while moving forward.

The temporary `CommanderClimbComponent` records one crossing. It disappears
on release or landing. The ordinary foot offset carries the height of roofs and
wall walks alike. No building changes its grid passability. Releasing control on a roof uses the same ground recovery as
other obstructed positions, then the commander drops to street level.

### On the back of an animal

`CommanderRideComponent` names the animal a led commander is on and how far he
is with getting on or off it. It is all the state there is: `mount_under()`,
`rider_of()` and the rest in `game/core/commander_ride.h` are read from it.
While he rides, his own position stays the truth. The motor moves the seat
with the long body of the animal round it, and the animal is put under him at
the end of the tick. The rider's own yaw is the way he looks. The animal keeps
its own, and turns no faster than `MountBuild` allows at its pace.

`CommanderRuntime::clear_way()` looks ahead as far as the animal gets in a third
of a second and takes the nearest way round what stands there. Where it has no
room to turn it goes straight on, or backs out.

An elephant stays the unit it is, with its owner and its health. Only its
orders are dropped, every tick, and a raft no longer waits for it. A horse from
a stable is no unit. Nobody selects it, counts it or attacks it, and
`SaddleHorseSystem` moves it only when it has lost its rider at speed: it runs
out, and pulls up before whatever is in its way.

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
| `game/core/wall_walk_geometry.h`                  | the measures of walls, walks, stairs and gatehouses        |
| `game/systems/navigation/wall_walk_*.{h,cpp}`     | the walks on the walls, and the ways up, along and down    |
| `game/systems/wall_walk_system.cpp`               | leading companies over them                                |
| `game/util/{turned_box,box_field,box_walk}.h`     | boxes on the ground, finding the near ones, passing them   |
