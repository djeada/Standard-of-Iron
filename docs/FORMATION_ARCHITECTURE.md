# Formations

A line of Roman swordsmen can march in testudo. The line tells each troop
where to stand in the army. The testudo tells each soldier where to stand
inside a troop and which way to hold a shield. When the army reaches a
gate, the ranks can narrow for the crossing and open out on the other side
without losing the original order.

Those decisions run at different scales. A troop is one simulation entity
with a position, a facing and a set of soldiers. Its unit layout assigns a
slot to each soldier. An army formation assigns a slot to each troop. A
stance such as Guard can change how a troop fights, and a passage can
temporarily change how the soldiers fit around it.

## Inside a troop

A soldier's index, the layout and the formation seed determine a local
offset and facing. Moving or turning a troop transforms those offsets
together. The soldiers keep their places in the ranks even as their
positions on the map change.

The [layout resolver](../game/formation/unit_layout_resolver.cpp) starts
with the troop profile. A builder at a construction site can use a working
layout, while a spearman bracing for a charge can use a defensive one. The
resolver tries the nation's variant first. For example, Roman infantry
can use [`rome.close_order_infantry`](../assets/data/formations/unit_layouts/rome_close_order_infantry.json)
in place of `close_order_infantry`. The JSON supplies spacing, stagger and
small variations in position and facing. The [formation data guide](../assets/data/formations/README.md)
explains how a variant overrides the built-in layout.

An ideal slot and a soldier's current position can differ. The soldier may
be stepping around a tree or returning to the ranks after a fight.
[Formation combat geometry](../game/systems/formation_combat_geometry.h)
provides two useful queries. `living_slot_indices()` identifies the surviving
soldiers. `soldier_spatial_anchors()` supplies their positions for targeting,
weapon traces and casualty effects. Use these when an attack must line up
with the soldier on screen.

### Default roster comparison

A useful way to judge a layout is to watch the weapons. Sixteen Balearic
slingers stand in six files over three staggered ranks. Their nominal
footprint in the comparison is 6.3 × 3.3 m. The space between files leaves
room for the overhead cast.

![Sixteen Balearic slingers before and after the spacing change, from the same camera position](screenshots/slinger-layout-arena.webp)

The [full roster comparison](screenshots/unit-layout-comparison.webp)
shows Rome, Carthage, Iron Sepulcher, Gaul and Iberia at the same scale
and seed. Each disc marks a soldier's anchor and collision radius. To see
the models from the same camera angle in the game, load a
`unit_layout_roster_*` scenario in [Arena](../tools/arena/README.md).

Roman swordsmen stand in compact staggered ranks, while Carthaginian and
allied blocks bow forward. Spearmen stand deeper and archers in shallower
ranks. Velites leave room behind each rank for their throws. Skeleton
swordsmen use a dense rectangle and skeleton archers use two ranks.

Mounted swordsmen form a wedge. Mounted spearmen use staggered ranks with
room for lances, while mounted archers have three looser ranks. Builders
spread around their work site. Healers, grave priests, commanders, civilians,
elephants and siege engines each occupy a single central slot.

### Defence Mode

Select swordsmen, press G and click the ground to guard a post. The ranks
raise their shields in sequence. Right-click a destination to march with
the shields up. The troop strikes enemies in reach. Guard again or order an
attack to open ranks. Reversing the transition starts from the current pose.

[Rome's testudo](../assets/data/nations/roman_republic.json) takes three
seconds to form. The front rank faces the threat and the inner ranks make
a roof. Once locked, the formation takes 15% of normal frontal missile
damage and 38% for shots that hit the roof. It moves at 42% of normal
speed and deals 38% of normal attack damage.

[Carthage's shield wall](../assets/data/nations/carthage.json) forms in
two seconds and moves at 58% of normal speed. It takes 45% of frontal
missile damage and 55% of frontal melee damage. Its flanks and rear are
exposed. A volley from behind can do more damage than it would against
the same swordsmen in open ranks.

Both nations define these multipliers under `defensive_unit_layout`.
The direction of a missile hit depends on the launch point and the
defender's facing at impact. This is why turning a shield wall during
a volley can change the outcome even after the arrows are in flight.

### Squeezing through gaps

The [traversal layout](../game/systems/movement/unit_traversal_layout_system.cpp)
tests the ground from the troop centre to each flank. When both sides
are blocked, it brings the slots closer together over several ticks.
The number of files and the soldiers' slot indices stay the same. Each
soldier still has to fit beside walls, buildings and trees. On open ground
the spacing returns to normal. See [how soldiers pass each other](PATHFINDING_ARCHITECTURE.md#how-soldiers-pass-each-other)
for the difference between moving the troop centre and moving one soldier.

## Army formations

A normal right-click spreads the selected troops around a destination.
Press V to give them a standing formation order. The
[formation registry](../game/formation/army_formation_registry.h) keeps
the members, their slots, the anchor and facing, the requested shape and
the options needed to maintain it. These survive a save and reload.

The requested shape is the _intent_. A _doctrine_ specifies how a nation
fills it. [Rome](../assets/data/formations/army/rome.json) and
[Carthage](../assets/data/formations/army/carthage.json) both offer a Line,
but their templates can assign troops to different roles. Rules match
tags such as `spear_infantry` and `cavalry`. The first matching rule
claims the troop. This lets a new troop use existing templates by declaring
its roles.

### The shapes

At default spacing on open ground, a faction array places staggered ranks
behind one another. A Line brings fighting reserves forward, leaving
commanders and support behind. Its broad rank normally takes up to twelve
fighters before splitting. A Column starts with one file for up to three
troops, two for up to ten and three for larger groups. Frontage, depth
and terrain can change the result. The [row calculations](../game/formation/formation_row_split.cpp)
show how the planner balances those constraints.

Defensive surrounds vulnerable troops with an outward-facing perimeter.
For three to seven troops on the outside it uses a ring, then a hollow
square for larger groups. Assault puts one troop at the point of a wedge.
Encirclement curves the wings forward and needs mounted troops. Siege
escort screens the engines with infantry and requires an engine in the
selection.

### Battle orders

Three historical deployments have dedicated [placement rules](../game/formation/formation_battle_orders.cpp).
Two also change shape in response to the enemy. Their
[manoeuvres](../game/formation/army_formation_manoeuvre.cpp) depend on
who is fighting and where the enemy has advanced.

Rome's triplex acies places the hastati in front, the principes behind
their gaps and the triarii at the rear. Spearmen get priority in the
rear rank. The planner starts with lanes at least 6 m wide before scaling
for spacing. Velites screen the front and cavalry cover the wings.

Watch the middle rank in `battle_order_zama`. When an enemy elephant
approaches within 60 m of the infantry, the principes shift behind the
hastati over five seconds. The staggered gaps line up, the screen falls
back and a charging elephant can run through the lanes before turning to
fight.

Carthage's convex crescent puts allied infantry in the projecting centre
and Carthaginian infantry on the wings when both are present. With a
single infantry contingent, the planner divides it between centre and
wings. Cavalry take the outer flanks.

In `battle_order_cannae`, watch where the enemy goes as the centre yields.
While at least a quarter of the centre is locked in melee, the centre
gives ground. A full withdrawal takes 40 seconds at the base rate and
speeds up under heavier pressure. When it reaches 70% of its travel, the
wings begin a 90° turn inwards over ten seconds. Troops following the
retreating centre can end up exposed on both flanks.

Carthage's elephant screen places a widely spaced row of war elephants
ahead of the main body. The selection must include elephants. The planner
can then keep the infantry line intact behind them.

## From order to ground

Drag a line across a ridge. The preview may show two ranks even when the
same selection fits in one on the plain. The preview and the committed
order use the same [army planner](../game/formation/army_formation_planner.cpp).

1. Build a local layout. The doctrine assigns roles and the intent sets the
   shape. Each slot has a width and depth large enough for its troop. The
   planner separates overlapping footprints.
2. Place the layout at the requested anchor and facing. Check the footprint
   of each slot against terrain and the other slots. A valid centre point
   alone would let the outer files hang over the ridge.
3. If the shape doesn't fit, try shifting the anchor or reducing the
   frontage. For individual slots, try nearby ground in
   [walking order](PATHFINDING_ARCHITECTURE.md#places-are-found-on-arrival).
   If any slots remain blocked, the planner tries the layout at 75% of
   its size and then, if necessary, at 50%.

Moving the cursor without changing the facing or frontage lets the
preview reuse a local layout. The layout signature includes members,
doctrine, intent, facing, spacing, frontage and options. The anchor stays
out of the signature because only placement depends on it.

A plan can include adjusted or blocked slots. The panel reports how many
fit. If none fit, the doctrine lacks the requested template or the
selection lacks a required role, the planner returns a reason. The
[computer opponent](../game/systems/ai_system/ai_formation.cpp) also uses
the planner to organise its musters and battle lines.

## On the march

The formation's anchor and facing define a moving frame. Each slot is
an offset in that frame. To turn the army, the simulation rotates the
frame and recalculates the places the troops should occupy.

At the start of a march, [`muster()`](../game/formation/march_geometry.cpp)
tries different ways to fit the new shape over the troops where they
stand. When the player hasn't asked to preserve member order, a
[Hungarian assignment](../game/formation/formation_assignment.cpp)
minimises total squared walking distance among compatible troops. The
planner also weighs how far the army would need to turn. A line ordered
to face the opposite way can exchange places across the formation instead
of wheeling through half a circle.

On a straight march with everyone close to their slot, the anchor travels
at 90% of the slowest marcher's pace. That margin lets a straggler catch
up. The anchor slows as the worst lag grows and spends part of its speed
on turning. [Marching troops](../game/formation/army_formation_march.cpp)
aim for where their slot will be in one second. A troop ahead of its slot
can wait for the line to catch up.

The anchor follows a route that accounts for the widest troop and the
most restrictive terrain requirements. When a slot falls over water or
inside a building, the troop aims for nearby walkable ground. As the army
nears its destination, the [formation runtime](../game/formation/army_formation_runtime.cpp)
checks whether the marching shape still fits. If it does, everyone keeps
their place. Otherwise it fits the formation again around the goal.

### What combat changes

The march leaves troops alone while they fight, hold, guard, build or
follow direct player control. When at least 34% of the marchers have a
target or a melee lock, the frame stops advancing. Ordinary formations
recentre on the troops. Historical battle orders keep their frame for
the manoeuvre. During melee, a troop from a later rank can step into a
vacancy. After melee the survivors can reform.

[Cohesion](../game/formation/army_formation_cohesion.cpp) is the fraction
of occupied, placeable slots whose troops are within 1.35 times the
formation spacing of their positions. Facing is checked separately.
For example, if four of ten troops are in place, a stationary formation
has cohesion 0.4. This is below the disruption threshold of 0.45, so
the formation takes 8% more damage.

Even at full cohesion, the army needs every troop facing within 4° of
its slot to count as formed. A formed army takes 12% less damage.
Marching and reforming carry neither modifier. These factors apply
separately from a troop's shield protection.

## The player's controls

Select troops and press V or choose Formation. For a single troop the
action is Face troop. Choose a shape by pictogram or number key. A
crossed-out option explains which roles are missing. Fine tuning adjusts
frontage, depth, spacing, reserves, flanks, missile placement and how the
planner handles mixed nations.

Drag with the left button to specify frontage, or click once to deploy at
the current width. For one troop, drag towards the desired facing. The
wheel turns the front and Ctrl+wheel adjusts depth. Right-click or press
Esc to cancel.

A heavy edge and chevron mark each front. A diamond marks an adjusted
slot and an X marks a blocked one. Check the fit count, shift and
narrowing before releasing. The selection summary distinguishes Layout
(the soldiers' arrangement), Stance (how they fight) and Order (what
they're doing). The army badge reports phase and cohesion.

A move, run, attack-move or queued waypoint for the whole army preserves
its formation settings. A short move can keep the front facing the
enemy. Sending a troop to attack a particular target, patrol or stop
takes it out of the formation.

At ordinary zoom, selected troops show a roof for Testudo, a wall for
Shield Wall, a point for Wedge or spaced dots for Loose order. These
markers share a limit of 32 per frame and disappear during transitions
or compression. The selection text stays available.

The Shielded and Exposed labels on focused damage numbers compare the
actual health lost with the result without the defender's layout effect.
The comparison keeps attacker output and army cohesion fixed. Rounding,
overkill or mixed outcomes can leave no clear difference to label.

## Looking at formations

In Arena, `army_formation_shape_gallery` cycles a mixed Roman army through
six shapes on a wide field. Compare each troop's position with its slot
and movement goal in the trace. If a custom Line looks too deep, check
the available width first. A 70 m line needs more than the default 36 m
floor.

For a closer look at layout alone, the
[silhouette test](../tests/headless/formation_ux_lab_test.cpp) prints
the slots for seven intents at sizes from 3 to 24 troops. Run it from
the repository root after building the [tests](../tests/README.md).

```sh
SOI_UX_LAB=1 LC_ALL=C build/bin/combat_balance_tests --gtest_filter='FormationUxLab.Silhouettes'
```

Use `FormationUxLab.ReformMixedArmy` or `FormationUxLab.ReformTrace`
with the same environment to inspect transitions. The
[planner tests](../tests/formation/army_formation_planner_test.cpp)
cover the geometry of individual shapes.

### Matched comparisons

Two Arena scenarios use the same starting positions and timing as the
[headless comparison tests](../tests/headless/battle_order_behaviour_test.cpp).
Each test records commands, replays eight seconds in a fresh session and
checks the simulation digests. The test XML includes the measurements.

- `formation_compare_shield_wall` puts identical Carthaginian swordsmen on
  Guard against Roman archers. Compare health lost facing the volley
  with health lost facing away.
- `formation_compare_testudo` sends two Roman sword troops the same
  distance after four seconds. Only one raises shields. Compare how far
  each travels in the next four seconds.

```sh
build/bin/combat_balance_tests --gtest_filter='FormationComparisonTest.*'
```
