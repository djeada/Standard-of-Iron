# Formations

An ancient battle was decided by shape. A Roman army deployed in three lines
with gaps between the maniples; Hannibal at Cannae bowed his centre forward and
let it be pushed back until the Romans were inside a bag. A formation system for
this game has to make those shapes real: recognisable at a glance, kept on the
march, and still standing when the fighting starts.

There are two layers of formation, and they are deliberately separate:

- **A unit layout** arranges the soldiers _inside one troop_. A troop of eighty
  swordsmen is one entity in the simulation, and the unit layout says where each
  of the eighty men stands within it.
- **An army formation** arranges _troops relative to one another_: which troop
  stands on the left wing, which in the reserve, how the whole army faces.

On top of those, two more states are kept apart: a troop's **combat stance**
(hold ground, guard) and its **Defence Mode** (testudo, shield wall). Mixing any
of these into one "formation state" was the source of most early bugs: a
defensive stance that changed army membership, a march that reshuffled ranks.

## Inside a troop: unit layouts

A unit layout turns a soldier's stable index into a local offset and facing.
The shape families are `Ranks`, `Wedge`, `LooseOrder`, `Column`, `Cluster`,
`Circle`, `Shell` and `Arc`, and each is tuned by authored parameters: spacing,
rank stagger, echelon drift, a curve in the front rank, jitter, grouped files
with seams between them.

Layouts carry nation identity through geometry, not only colour. Roman troops
stand in broad, regular, staggered ranks; Carthaginian and allied troops in
denser, looser blocks. A troop profile names a generic layout ("normal",
"marching", "defensive"), and the library first looks for a doctrine-specific
version (`rome.normal`) before falling back to the generic one. Data lives in
`assets/data/formations/` and is applied on top of built-in defaults, so new
variants need no new code.

Layouts are deterministic. A soldier's place comes from his index and the
layout, never from where he happens to be standing, so moving or turning a
troop never reshuffles it. When men fall, combat and rendering agree on who is
still standing through one shared list, `FormationCombat::living_slot_indices()`.
Every system that needs an exact soldier position (combat geometry, the
commander's targeting, weapon traces, casualty effects) reads it from
`FormationCombat::soldier_spatial_anchors`, rather than each working out its own.

### Default roster comparison

The [before-and-after comparison](screenshots/unit-layout-comparison.webp)
shows every authored troop in Rome, Carthage, Iron Sepulcher, Gaul and Iberia
at its default roster size. The panels share one scale and use the same
formation seed. Each disc shows a soldier anchor and its collision radius.

![Before and after Arena captures of 16 Balearic slingers at the same camera distance](screenshots/slinger-layout-arena.webp)

| Troop                                                                      | Default silhouette and clearance                                                                                                                        |
| -------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Swordsmen                                                                  | Compact staggered Roman ranks and bowed Carthaginian and allied blocks.                                                                                 |
| Spearmen                                                                   | Deeper ranks give the spears room. Rome staggers its files, and Carthage bows its line.                                                                 |
| Archers                                                                    | Shallow staggered Roman ranks and curved Carthaginian ranks with continuous spacing between files.                                                      |
| Slingers                                                                   | Six files over three staggered ranks. The spacing leaves room for the overhead cast. The default 16-slinger footprint in the comparison is 6.3 × 3.3 m. |
| Velites                                                                    | A shallow crescent with space behind each rank for javelin throws.                                                                                      |
| Mounted swordsmen                                                          | A tapered wedge with deeper spacing for the horses.                                                                                                     |
| Mounted spearmen                                                           | Staggered ranks with depth for horses and lances.                                                                                                       |
| Mounted archers                                                            | Three loose, offset ranks with more space between files than the lancers.                                                                               |
| Skeleton swordsmen                                                         | A dense rectangular block with enough space between bodies.                                                                                             |
| Skeleton archers                                                           | Two straight ranks form a shallow firing line.                                                                                                          |
| Builders                                                                   | A compact, offset work crew at rest. The crew spreads around the site during construction.                                                              |
| Healers, grave priests, commanders, civilians, elephants and siege engines | One member anchored at the troop centre. The model defines its silhouette.                                                                              |

Load an Arena scenario named `unit_layout_roster_*` to see the shipped models
at the same camera distance and angle across factions. Each scenario shows
the default roster without per-squad count overrides.

### Defence Mode

Give swordsmen a Guard order on the ground (**G**, then click). Each rank
raises its shields in turn. Right-click a destination to move the post with
the troop. The soldiers keep their places and only strike enemies in reach.
Guard again or order an attack to open ranks. Reversing the order partway
through the transition picks up from the current pose.

- [Rome](../assets/data/nations/roman_republic.json) forms a **testudo**
  (`Shell`). The front rank faces incoming fire and the inner ranks make a
  roof. Even shots from the flank or rear meet shields. This is the slower
  formation and leaves little room for sword work.
- [Carthage](../assets/data/nations/carthage.json) forms a **shield wall**
  (`Arc`). Staggered files hold round shields forward. The wall forms and
  moves faster and resists frontal melee, but its flanks and rear are exposed.

The `defensive_unit_layout` in each nation's data sets eligibility, formation
and release times, movement, turning and damage multipliers. Protection and
reduced attack output apply once the shields lock. A missile's launch point
and the troop's facing on impact determine which side takes the hit.

### Squeezing through gaps

A troop routed through a gate or a narrow bridge is several metres wider than the
gap. While it passes, a temporary **traversal layout** remaps its soldiers into
fewer files, and every soldier's position is checked against the real footprint
of nearby walls, buildings and trees. A flank file that would land inside a wall
is pulled in, so nobody walks through masonry. Once through, the troop opens out
again. The order of authority is fixed: the army picks where the troop goes, the
unit layout says how it stands, and the traversal layout may temporarily
override that in a tight spot.

## Across troops: army formations

An army formation is a committed group of troops with one **doctrine** (how a
nation fights), one **intent** (what the player asked for), an anchor and
facing, a set of options, and a slot for each troop. It lives in
`ArmyFormationRegistry` and is saved with the match.

Intent and doctrine are separate questions. Rome and Carthage both have a Line,
but they fill it differently: different roles in different places, different
frontage, depth and reserve. Templates match troops by **role tags** (line
infantry, spear infantry, cavalry, skirmisher, reserve, command, siege) rather
than troop types, so a new troop type slots into existing doctrines by declaring
its roles. Doctrines are data only, one file per nation in
`assets/data/formations/army/`; a new nation's way of fighting is a new file.

### The shapes

Every intent has a shape you can recognise from the formation panel's pictogram,
at any army size:

| Intent            | Shape                                                                                                                                                  |
| ----------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------ |
| **Faction array** | The nation's battle line: two ranks, chequered so the second rank covers the gaps in the first; three for a doctrine that fights deep.                 |
| **Line**          | One broad rank of every fighter, as wide as the ground allows. A second rank only beyond twelve fighters.                                              |
| **Column**        | Narrow and deep: one, two or three files, ranks full from the front.                                                                                   |
| **Defensive**     | Closed, facing outward: a ring for up to seven troops on the outside, a hollow square beyond, with archers and support sheltered inside. Never a file. |
| **Assault**       | A wedge: one troop at the point and wider rows behind, tapering at every size down to three troops.                                                    |
| **Encirclement**  | One curved rank whose ends are the horsemen, curling forward as horns.                                                                                 |
| **Siege escort**  | The engines behind a screen of infantry. Needs a siege engine.                                                                                         |

Line takes a doctrine's fighting reserve into the rank. A Roman doctrine holds a
reserve row back, and without that fold a Roman Line looked exactly like the
Roman array. Priests, healers and commanders are not folded into the line; they
stay behind it.

### Battle orders

Three historical deployments are offered by the doctrines that used them: Rome
the **triplex acies**, Carthage (with its Gallic and Iberian allies) the
**convex crescent** and the **elephant screen**.

- **Triplex acies.** Three lines of maniples: hastati in front, principes behind
  standing on the hastati's gaps (the quincunx), triarii at the rear, about a
  fifth of the infantry and every spearman. Neighbouring maniples are separated
  by lanes at least 6 m wide, enough for a war elephant to pass without
  trampling either side. Velites screen ahead, cavalry take the wings.
- **Convex crescent.** The allied infantry forms a centre that bows forward; the
  Libyan infantry forms the wings, standing back and level with its ends; the
  cavalry is beyond them.
- **Elephant screen.** The elephants stand in a widely spaced row well ahead of
  the battle line.

These orders do more than stand there. They **manoeuvre** in battle
(`army_formation_manoeuvre.cpp`):

- **The yielding centre.** When a quarter of the crescent's centre is locked in
  melee, it starts to give ground: over about forty seconds (faster if
  outnumbered) its troops step back, still fighting, until the convex line has
  become concave. Enemies pressing after them walk into the bag.
- **The wings wheel.** Until then the wings hold and do not go looking for a
  fight. When the centre has yielded far enough, each wing swings 90° inward
  onto the flanks of whatever has pushed into the pocket. That is Cannae.
- **Lanes against elephants.** When enemy elephants come within 60 m of a
  triplex acies, the principes step sideways behind the hastati, so every lane
  runs straight through all three lines, and the velites fall back through them.
  That is Zama. An elephant aimed at such a line looks for a clear lane, runs
  down it and out the back, and only then turns to fight. Infantry does not step
  into its path, so its trample reaches nobody.

The Arena scenarios `battle_order_cannae` and `battle_order_zama` fight these
out with real armies.

## From order to ground

When you drag out a formation, the planner (`ArmyFormationPlanner`) works in
three steps:

1. **Lay out.** Each troop takes the first line of the doctrine whose role tags
   it matches, and that line gives its role (front line, wings, reserve,
   support, command). The doctrine lists its lines front to back. The intent
   then draws its shape for the whole army, and roles only decide who stands
   where in it: fighters in front, missile troops ahead or behind as the
   placement says, engines, commander and crews at the back. This step does not
   know where on the map the formation will stand. Its result is keyed by a
   _layout signature_, so while you move the mouse only the next two steps
   rerun.
2. **Separate.** Each slot is sized for the whole troop in it, and slots are
   pushed apart until no two troops overlap.
3. **Fit to the ground.** Each slot is placed in the world and checked: the
   whole troop rectangle must be on walkable ground, clear of every other slot,
   and on the same side of any wall as the spot the army is sent to. If too many
   do not fit, the army moves over a little or the frontage narrows. A Line on a
   narrow ridge becomes two ranks rather than spilling off the edge. Whoever is
   still without a place looks beside it, then takes the free ground nearest to
   the spot on foot (see
   [PATHFINDING_ARCHITECTURE.md](PATHFINDING_ARCHITECTURE.md#places-are-found-on-arrival)).
   If there is no room for all of them, the same shape is drawn closer together,
   down to half its size, before anybody stays outside.

A plan that cannot be fielded (the doctrine lacks the intent, the selection
lacks the roles, nothing fits) is rejected with a reason, never silently replaced
by another shape.

The preview you see while placing _is_ the plan: the same planner, the same
fitting. The panel reports how many slots had to be nudged and why.

## On the march

An army moves as one body. The shape is a frame, an _anchor_ and a _facing_, with
every place fixed around it. Moving the army means moving that frame; nothing
else has to be remembered. What a formation stores is short: who is in it, the
places, where the frame stands now, the route still ahead of it and the facing
it should arrive with. Everything else (whether it is marching, how well it
holds together, where each troop should be walking this second) is worked out
from that and from where the troops stand.

**Forming up** happens under way. An order lays the new shape over the troops
where they stand and gives every place to the nearest troop of the right kind
(a Hungarian assignment over squared distances, so that two troops each step
over rather than one walking past the other). Because a battle line is much the same seen from
behind, the army also asks which of its own flanks would make the best front:
told to turn about, the ranks face round instead of the whole line swinging
through half a circle. It picks whatever costs the least walking.

**The frame waits for its troops.** It goes at nine tenths of the pace of the
slowest, so that whoever falls behind can close up, and slows to a crawl while
somebody is far from his place. That one rule covers forming up, wheeling and
catching up after a detour. A wheel turns the frame as it marches, so the army
comes round as a block.

**Troops steer for where their place will be** a second from now. A troop ahead
of its place waits for the line instead of walking back to it, and one with a
long way to go turns to face it. Troops of one army do not dodge each other
while they hold their places: the shape already keeps them apart, and two
companies each waiting for the other to pass never would.

**Around obstacles** the anchor follows a route that the pathfinder says is
open. A place that falls into a river or a house for a moment is taken up on the
nearest ground instead, so a broad line narrows onto a bridge and opens out again
beyond it.

**On arrival** the army looks at the ground again. If somebody cannot stand in
the place he marches in, the shape is laid out anew around the spot, and the army
stays on the way it is on. If everybody can, nobody changes places. How near is
near depends only on how many troops there are, never on how wide they stand: an
army wider than its way is long has to set out before it can arrive.

Some rules keep it honest in battle:

- **A formation never pulls a fighter out of a fight.** Troops that are fighting,
  holding, guarding, building or led by hand are left alone. Once a third of the
  army is in the fight, the march halts and the frame goes where the troops go.
- **Gaps are closed.** While there is fighting, the nearest man behind a gap
  steps up into it. Afterwards the survivors form the shape anew.
- **Cohesion is measured every tick** from the troops themselves. At 0.45 or below
  a standing formation is _disrupted_ and takes more damage; formed, it takes
  less.
- **The shape belongs to the army.** A later order for the whole army (a click on the ground or
  the minimap, a run, an attack-move, a queued waypoint) asks the army for its
  standing order: the same intent, options and width as before. A short shift of
  ground keeps the front where it is, so an army does not turn its back to the
  enemy to move ten metres.
- **An order meant for the troops themselves ends the formation.** Attacking a
  chosen target, patrolling or stopping takes a troop out of it.

## The player's controls

The selection summary keeps three answers together. A standing army order
alone cannot tell you whether an individual troop has raised its shields.

| Question                                      | Control                                                                                | What to look for                                                                                                                           |
| --------------------------------------------- | -------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------ |
| How are the soldiers arranged within a troop? | The troop profile, doctrine and current state choose the layout.                       | **Layout** names the current shape. Wedge leads with a narrow point. Loose order leaves wider gaps.                                        |
| How should they fight?                        | Choose **Guard** and a post, or **Hold** for eligible troops.                          | **Stance** changes as the command takes effect. Watch the layout progress to see when shields actually lock.                               |
| Where should they go?                         | **Face troop** places and turns a single troop. **Formation** arranges several troops. | **Order** shows the activity or standing army intent. The army badge reports phase and cohesion. Mixed selections are labelled separately. |

Right-click the ground to move. A regular group spreads out around the
destination without creating an army. To open the planner, select troops and
choose **Formation** (**Face troop** for one troop) or press **V**.

Select an army intent by pictogram or number key. A crossed-out option explains
what is missing on hover or key press. Fine tuning adjusts frontage, depth,
spacing, reserves, flank and missile placement, and mixed-nation handling.
Drag a line with the left button to set the army's frontage. For one troop,
drag towards the desired facing. A left click deploys without drawing a line.
The wheel turns the front and Ctrl+wheel adjusts depth in placement mode.
Right-click or press Esc to cancel without issuing a move.

The preview uses the planner's fitted positions. A heavy edge and chevron mark
each front. The arrow starts at the fitted pivot. A diamond marks a position
adjusted to fit terrain and an X marks a blocked position. Check the fit count
and any narrowing or shift before releasing. A refusal explains the problem
without announcing a deployment. These outlines and the arrow share the
terrain-following ground marker batch and emit no light.

At ordinary zoom, selected troops show a roof for Testudo, a wall for Shield
Wall, a point for Wedge or spaced dots for Loose order. These symbols use the
order marker visibility rules and a budget of 32 per frame. They disappear
while a layout changes or squeezes through a passage. The selection text
remains available independently of colour and marker visibility.

Roman swordsmen on Guard trade speed and attack output for all-round missile
cover. Carthaginian swordsmen should face incoming fire to benefit from the
strong front of their Shield Wall. **Shielded** and **Exposed** on focused
damage numbers mean the defender's layout actually reduced or increased the
health lost. The comparison keeps army cohesion and attacker output fixed.
Rounded ties, overkill ties and mixed outcomes receive no such label.

The computer opponent uses the same planner and runtime: its musters and battle
lines are real formation plans (`plan_ai_formation`).

## Looking at formations

- **The silhouette lab** prints every slot of every intent for armies of 3 to 24
  troops: `SOI_UX_LAB=1 LC_ALL=C combat_balance_tests
--gtest_filter='FormationUxLab.*' 2>/dev/null`. `ReformMixedArmy` and
  `ReformTrace` replay a mixed army re-forming through every intent.
- **The Arena** runs `unit_layout_*` and `army_formation_*` scenarios on the real
  game. `army_formation_shape_gallery` re-forms one Roman army through every
  shape on a wide field, and the scenario trace records each troop's position,
  movement goal and formation slot, so you can see whether it settled where it
  was sent. Widen the arena floor before judging a Line: on the default 36 m
  floor the planner rightly narrows it.
- **The planner tests** (`army_formation_planner_test.cpp`) hold each shape to its
  definition at every size: the line is one rank, the wedge tapers, defensive
  closes and faces outward, the horns curl forward.

### Matched comparisons

The Arena scenarios share their starting positions and timing with
`combat_balance_tests --gtest_filter='FormationComparisonTest.*'`. Each test
records commands, then runs the same eight seconds in a fresh session through
the replay player and checks the simulation digests. The test XML includes
the measured values for both lanes.

- `formation_compare_shield_wall` puts identical Carthaginian swordsmen on
  Guard against identical Roman archers. Compare health lost facing the
  volley with health lost facing away from it.
- `formation_compare_testudo` sends two Roman sword companies the same
  distance after four seconds. Only one raises shields first. Compare how
  many metres each covers in the next four seconds.

When something looks wrong, find the layer first:

| Symptom                                     | Look at                                                                                     |
| ------------------------------------------- | ------------------------------------------------------------------------------------------- |
| Soldiers wrong inside one troop             | its layout profile, the doctrine variant, traversal or Defence Mode state                   |
| Troops wrong within the army                | role tags, intent, options, the local layout, the ground fit                                |
| Right in the preview, wrong after the march | the frame (`march_geometry`), blocked slots, the troops' movement goals against their slots |
| Combat and rendering disagree on a soldier  | the shared soldier anchors and living slots                                                 |
