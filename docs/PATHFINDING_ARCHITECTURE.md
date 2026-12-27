# Pathfinding and movement

Send a line of infantry across a narrow bridge. The line closes up at the
entrance, crosses the deck and spreads out on the far bank. Three different
parts of the simulation make that possible.

The navigation grid decides whether a route exists. The route planner finds
room for the troop along it. Each soldier then makes small adjustments to keep
clear of neighbours and scenery. A bridge can carry a troop wider than its
deck because the search only needs a path wide enough for one soldier.

To follow that crossing in [Arena](../tools/arena/README.md), run this from
the repository root after building `arena_app`.

```sh
build/bin/arena_app --scenario path_bridge_column
```

## From a click to a route

[Movement orders](../game/systems/movement/movement_orders.cpp) record the
player's destination separately from the point a troop is steering towards.
That distinction matters in a fight. A troop chasing an enemy can move away
from its orders, then [resume the march](../game/systems/order_resume_system.cpp)
when the fight ends. A troop already locked in melee can receive a new order
while it waits to disengage.

A click inside a building needs a usable destination. The
[target resolver](../game/systems/movement/movement_orders_targets.cpp)
finds the nearest place to stand and also searches back towards the troop.
It prefers the approach side if that adds at most 1.5 m to the distance from
the click. Otherwise it uses the nearest point.

Once the planner has a destination, two values in
[`MovementComponent`](../game/core/component_core.h) describe the trip.

- `sent_to` holds the requested destination when the order has one.
- [`Route`](../game/core/route.h) stores the corners of the path, the distance
  along the path at each corner and the distance already travelled.

The next corner, endpoint and remaining distance all come from the route.
A route can end short of the order. For example, a closed gate may leave the
troop at the wall with no way to the courtyard. `falls_short()` detects a
missing route or an endpoint more than 0.75 m from `sent_to`. This is a useful
first check when a troop appears to have arrived but still has an order.

## The grid

[`Pathfinding`](../game/systems/navigation/pathfinding.h) stores a byte per
cell. Walkable ground, blocked terrain and forest each have a value.
`Occupied` marks scenery that leaves no room to stand. Trees, boulders and iron
ore get distinct values so a gather order can identify the resource.

The grid contains no moving troops. A column crossing the bridge can change
position every tick without invalidating the route behind it. The simulation
queries the world for nearby troops and the visibility grid for what an owner
can see. Use the shared queries in
[`CommandService`](../game/systems/movement/command_service.cpp) and
[`NavGrid`](../game/systems/navigation/nav_grid.cpp) to convert between
continuous world coordinates and grid cells.

### How a cell gets its value

[`Pathfinding::update_region`](../game/systems/navigation/pathfinding_grid_build.cpp)
rebuilds a rectangle in a particular order. A bridge has to override the
water beneath it, but a boulder on the deck still has to block the way.

1. Read the terrain and mark forest on open ground.
2. Apply building footprints and their margins. Reopen eligible strips of
   padding next to slopes, then apply doorways, bridge decks and hill entrances.
   A passage can clear a margin while leaving solid masonry intact.
3. Add props, including resources, and test the remaining space against
   buildings, props and bridge rails.
4. Close shut gates and refresh elevation and clearance data around the region.

Footprints, passages and gates use `cells_covering()` to agree on which cells
a rectangle covers. [`StandingRoom`](../game/systems/navigation/standing_room.cpp)
answers a harder question. Two tents may leave an apparent gap too small for a
soldier. It tests the cell centre and, if necessary, a 5 × 5 grid of positions
against the nearby shapes. A rail crossing a cell rules it out even if one
side has room. Otherwise consecutive open cells could lead straight through
the rail.

A gate closing or a tree falling marks a region dirty. Rebuilding the affected
area avoids revisiting all 640,000 cells of an 800 × 800 map. A change to the
terrain topology can still require a full rebuild.

### Forests, hills and water

Forest cells admit light troops. Archers, slingers, builders and commanders can
use them, while swordsmen, cavalry, elephants and siege engines go around.
[`can_enter_forest()`](../game/units/spawn_type.h) lists the exceptions by
spawn type. Roads cut through the forest mask. An individual tree remains an
obstacle even for a troop that can enter the woods.

A plateau is accessible through its authored entrances. Slopes around the
rim block movement, including attempts to place individual soldiers there.
A* charges for climbing, so two routes of similar length can have different
costs. Rivers block movement along the visible course of the water, including
meanders. Fords allow wading, and bridge decks provide dry crossings.

## Searching for a path

[`RouteCorridorPlanner::plan`](../game/systems/navigation/route_corridor_planner.cpp)
first tests whether the troop can walk straight to the destination with room
to spare. On clear ground the destination itself is the only corner needed.

For a grid search, [A*](../game/systems/navigation/pathfinding_astar.cpp)
uses eight neighbours. A straight step costs 10 and a diagonal costs 14.
Turning costs one extra point, as does entering a cell next to an obstacle.
Climbs and fords add further penalties. The octile heuristic counts as many
diagonals as possible and covers the remaining distance with straight steps.
For a goal three cells east and two north, that gives a lower bound of
`2 × 14 + 10 = 38`.

Both side cells must be open for a diagonal step. Without that check, a
palisade with corners touching would leak troops between segments. The
Arena scenario `path_diagonal_wall_seal` reproduces this case.

The search caps clearance at a soldier's radius of 0.34 m. Asking for the
width of the whole line would rule out the bridge before the formation had
a chance to narrow.

### Regions, gates and cached paths

[Region labels](../game/systems/navigation/pathfinding_regions.cpp) identify
connected ground for each passability class. Before expanding cells towards
a sealed goal, the search looks for a reachable alternative nearby. This
avoids exploring a whole island in search of a way off it.

A closed gate normally separates two regions. A move order supplies the
owner ID so the planner can include gates that will open for that side.
A troop with an attack target omits this privilege. A scout outside the
walls should have a harder time drawing out the garrison.

The path cache distinguishes endpoints, passability, clearance and gates
available to the traveller. It can reuse partial paths too. When the grid
changes, the pathfinder checks which cached routes the change affects.
Generation numbers let successive searches reuse the cost, parent and
closed-set arrays without clearing the entire grid.

### From grid cells to corners

A shallow diagonal on the grid alternates straight and diagonal steps.
If a long column followed every change of heading, it would keep swinging
through 45°. The corridor planner measures how far the route can shift
sideways, including the space a few steps ahead and behind because a troop
has depth. It allows extra room beside walls and centres the route where
the passage is too narrow. Soldiers can step around individual resources,
so these don't count as continuous walls in the width calculation.

The planner then removes intermediate points wherever a straight segment
stays clear and within the corridor. Bridges, ramps, streets and gateways
all use this rule. A separate bridge centreline used to lead troops back
onto the deck just after they had stepped off it.

## Moving a group

A regular group move has a shared destination, but each troop needs its own
approach. [`GroupIssue`](../game/systems/movement/movement_orders_group.cpp)
computes the start and target centres in entity ID order. It uses the largest
clearance in the group and heavy passability if any member needs it. A mixed
group of archers and cavalry therefore plans around a forest.

For a shared route, each troop's final position determines its offset across
the direction of the whole march. Suppose a line marches north through a gate
and turns east just before it arrives. Measuring offsets against that last
eastward leg would project an east-west line onto a single lane. Using the
full march keeps the files in order. The lanes narrow where space runs out
and widen again on the far side.

Members can take a short independent route when the order allows it. If a
troop cannot join the corridor, individual searches run within a per-tick
budget. A group that needs to climb a wall takes individual routes from the
start.

### Places are found on arrival

The first set of slots is provisional. For a shared destination,
[`CompanyArrivalSystem`](../game/systems/movement/company_arrival_system.cpp)
groups troops by owner, order kind and destination, excluding anyone with
an attack target. It assigns final places as soon as one member's remaining
route drops to [`8 + 3 × √n` metres](../game/formation/army_formation_tuning.h).
For nine troops that means 17 m. Waiting until then lets the planner account
for a newly built wall or a courtyard that filled up during the march.

[`GroundAround`](../game/systems/navigation/ground_around.cpp) ranks nearby
cells by walking cost. A patch of ground two metres away across a wall may be
a long walk from the destination. Crossing a gateway carries a large penalty
unless the destination is inside the gateway itself. The planner tries closer
spacing before placing troops on the far side.

A [standing army formation](FORMATION_ARCHITECTURE.md#on-the-march) also has
an anchor, facing and assigned roles to preserve while the troops move.

## Keeping bodies apart

[`MovementPipeline::update`](../game/systems/movement/movement_pipeline.cpp)
runs five stages each tick. The route follower publishes desired motion.
Local avoidance adjusts the direction. The motor applies the movement, body
contact resolves overlaps and the traversal layout adapts the ranks to the
available width.

An infantry troop has one simulation position and many individual soldiers.
Two friendly troops can pass through each other's centres without queuing.
An elephant or wagon has a single body, so it needs a different rule.

[Local avoidance](../game/systems/movement/local_avoidance_system.cpp) steers
single bodies around friendly peers where space permits. Head-on, both turn
to their own right. [Body contact](../game/systems/movement/body_contact_system.cpp)
separates enemies and pairs of friendly single bodies. In a one-lane passage
even those friends can pass. A moving body can slide sideways around an
anchored one, such as a builder at work or a fighter in a melee lock. A
correction still has to fit on the ground.

### How soldiers pass each other

[`CrowdBoard`](../game/systems/combat_system/formation_crowd.cpp) first
compares the bounds and velocities of whole troops. Only pairs that can
meet within the next second need individual comparisons. The board keeps
soldier data together by troop, so the inner loop can scan a contiguous
range. A stationary troop can skip most of this work until something nearby
moves.

[`walk_formation_slot()`](../game/systems/combat_system/formation_soldier_walk.cpp)
estimates the closest approach to each neighbour, including soldiers in the
same rank. Each sidesteps to make up the predicted shortage of space. A
stationary rank closes up promptly once the last soldier passes. During a
march the offset decays more slowly, which keeps a file from weaving in and
out. In combat soldiers respond to immediate crowding.

The same code treats a cart as something to walk around and a wall as a
boundary. A soldier whose slot would fall beyond a wall stays on the troop's
side and slides along the face. Both kinds of obstacle use oriented boxes.
[`BoxField`](../game/util/box_field.h) locates nearby boxes and
[`box_walk.h`](../game/util/box_walk.h) provides the movement tests.

## When a unit gets stuck

Start by checking whether the unit can stand where it is. A building
finishing underneath a troop and a blocked turn on an otherwise valid route
trigger different recovery paths.

### Standing on invalid ground

The route follower pauses while the
[motor](../game/systems/movement/movement_system_motor.cpp) moves the troop
towards a standable cell. An idle troop stays idle afterwards. A marching
troop keeps its destination and replans from the exit. A troop sealed inside
a building can have a special first leg out of the footprint. Pursuit and
formation tracking cannot use that escape to cut through walls.

The motor checks progress once a second. If it gains less than a centimetre,
it can move the troop directly to an exit within 8 m. Recent damage prevents
this, as does a live enemy within a circle centred halfway to the exit with
radius `4 m + half the exit distance`. The correction emits
`InvalidCellEjectedEvent` and adds no walking distance. After the first second
even an immobile unit can move out at 0.5 m/s. With no exit, the motor
retries once a second.

### Following a blocked route

[`ObjectiveStall`](../game/systems/movement/route_follow_system_stall.cpp)
compares progress along the route with 20% of the distance the troop could
cover that tick. A sideways shuffle can move a unit without advancing it.
For a moving formation slot the motor projects the accepted step onto the
route direction, since the slot may stay the same distance ahead.

1. After 1.5 seconds of insufficient progress, replan. For a run of rejected
   steps, first try skipping a blocked corner with a clear approach beyond it.
2. After 4 seconds, try a sidestep and resume from there.
3. After 12 seconds, end the order as unreachable.

Twelve consecutive fully rejected steps can advance recovery one stage early.
A partial slide breaks that streak. Replanning preserves the elapsed stall
time, and a limit of 24 recovery attempts prevents endless retries. At the end
of a [short route](../game/systems/movement/route_follow_system_arrival.cpp),
a troop can wait for an obstruction to clear without repeatedly sidestepping
against the wall.

### Showing movement

Walking and running animations use accepted motion and displacement of the
troop centre during the current tick. A target or a stale velocity alone
cannot make a stationary troop walk in place. Direct control uses the
displacement accepted by the commander motor, which can run before the
world records its initial pose.

## On the walls

A wall needs more than a blocked strip of ground. The crest, walkway, stair
and gate towers have both a footprint and a height. The renderer, navigation,
camera, sight and picking code share those dimensions through
[`wall_walk_geometry.h`](../game/core/wall_walk_geometry.h).

[`WallWalkNetwork`](../game/systems/navigation/wall_walk_network.cpp)
connects walkable positions along the wall. It aims for a stair every 16 m
and at least one per walk where space allows. Gate towers end a walk.
Adding or removing a wall, gate or ladder changes the network.

The ordinary ground route leads to the foot of the stair.
[`WallWalkSystem`](../game/systems/wall_walk_system.cpp) then moves the
troop along a shared sequence of world positions. One troop uses a stair at
a time and its soldiers follow in single file, each tracking progress along
the same path.

## The commander on foot

Under direct control, movement starts with the player's keys. The commander
can walk beneath a balcony, land on it from above or collide with its edge.
All three positions can occupy the same grid cell. [`LedGround`](../game/systems/navigation/led_ground.cpp)
tests the actual shapes at the height of the commander's feet.

A step can rise up to 0.45 m. The uphill grade limit is 2 on hills and 1
on mountains. Deep water blocks movement. A glancing impact slides along
the surface. Wagons, siege engines and fallen elephants also have solid
bodies, so a lunge at a siege engine ends at its side. The Arena scenarios
`rpg_obstacle_slide` and `rpg_close_quarters` exercise these contacts.

### Traversing ledges in RPG mode

[`commander_jump.cpp`](../game/commander/commander_jump.cpp) distinguishes
a fresh press from a held key. A press can request a leap up to 1.6 m before
a gap. Holding Jump while running waits for the edge. The game samples the
flight and checks for clear footing up to 2 m below takeoff. The normal
motor still handles steering and collisions during the jump.

[`commander_traversal.cpp`](../game/commander/commander_traversal.cpp)
looks for a low obstacle with clear ground behind it, a ledge with room to
stand or a parapet with a walk behind it. It checks the crossing against
gates, rigid bodies and overhead obstructions. If an awning blocks the climb,
the search tries nearby positions along the wall.

[`CommanderClimbComponent`](../game/core/commander_climb.h) records the
starting point, approach velocity, lip, direction, landing point and elapsed
time. The vault height limit is 0.90 m and the climb search reaches up to
7.40 m. A fresh jump while braced against a wall can push the commander
towards another surface. Dodge or stagger can release the grip while the
commander is still hanging. Losing support also ends the climb.

The climb component lasts for one crossing. Landing on a roof changes the
commander's height and leaves the navigation grid unchanged. A climb itself
has zero stamina cost in [the locomotion code](../game/commander/commander_locomotion.cpp).
A jump to reach the wall still costs stamina.

### On the back of an animal

Press J beside a stable horse or a friendly elephant to mount.
[`CommanderRideComponent`](../game/core/commander_ride.h) records the
mount and the transition on or off it. The rider's position drives the
animation and movement of the pair. The motor moves the seat with clearance
for the animal, then positions the animal under the rider at the end of the
tick. The rider looks independently of the mount's slower turn.

[`CommanderRuntime::clear_way()`](../game/commander/commander_riding.cpp)
looks about 0.35 seconds ahead for a clear heading. When the animal lacks
room to turn it can continue straight or back out. A ridden elephant retains
its owner and health, but its ordinary orders are cleared. A stable horse
cannot be selected, counted or attacked as a troop. If it loses its rider
at speed, it runs on and slows before the next obstacle.

## Changing movement safely

For a new blocker, check how the grid represents it, what can reopen its
cells and which region becomes dirty when it appears or disappears. Test
both placing and removing it. For an arrival bug, set a time limit and
check the outcome of the order as well as the final position.

The [recovery tests](../tests/headless/stuck_recovery_test.cpp) include
a sealed objective, an invalid spawn, a replacement order and a formation
wider than a gate. After building the [test suite](../tests/README.md),
run them from the repository root.

```sh
build/bin/combat_balance_tests --gtest_filter='StuckRecoveryTest.*'
```

When a change affects performance, compare the same scenario before and
after. The [navigation counters](../game/core/nav_profile.cpp) distinguish
search work (`cells_expanded`), reuse (`route_cache_hits` and
`route_cache_misses`) and grid updates (`dirty_cells_rebuilt`).
