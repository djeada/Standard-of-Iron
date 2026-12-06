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

Defence Mode changes how soldiers stand inside a troop and nothing else: the
troop keeps its position, its orders and its place in the army. Rome forms a
closed **testudo** (a `Shell`, with shields raised front, back, flanks and
overhead). Carthage forms an open **shield wall** (an `Arc`). Each nation's data
picks the eligible troops, the layout, the time to form and break, and the
directional combat modifiers. The bonus applies only once the layout has fully
formed.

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
its roles.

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

1. **Lay out.** Sort the troops into roles and tiers (front line, wings, reserve,
   support, command), size the rows for the intent, and place every troop in
   local coordinates. This step does not know where on the map the formation
   will stand. Its result is keyed by a _layout signature_, so while you move the
   mouse only the next two steps rerun.
2. **Separate.** Each slot is sized for the whole troop in it, and slots are
   pushed apart until no two troops overlap.
3. **Fit to the ground.** Each slot is placed in the world and checked: the
   whole troop rectangle must be on walkable ground and clear of every other
   slot. A slot that does not fit searches outward for the nearest spot that
   does, and if too many are blocked the frontage narrows. A Line on a narrow
   ridge becomes two ranks rather than spilling off the edge.

Troops are assigned to slots by the minimum total walking distance (a Hungarian
assignment among troops of the same kind), so their straight paths never cross.
A plan that cannot be fielded (the doctrine lacks the intent, the selection
lacks the roles, nothing fits) is rejected with a reason, never silently replaced
by another shape.

The preview you see while placing _is_ the plan: the same planner, the same
fitting. The panel reports how many slots had to be nudged and why.

## Keeping the shape

Getting the plan right is half the job. Most of the hard bugs were in keeping it
true once the troops started walking. Two movement policies decide how a group
gets to its slots:

- **Reform at destination** (fastest). Each troop takes its own route straight to
  its final slot, all at the pace of the slowest member, and the formation
  assembles on arrival.
- **Hold the shape.** On open ground the group moves as one body, a _frame
  morph_. The formation's anchor and facing slide from where the troops stand to
  where they were ordered, and every slot moves with them. Slots start exactly
  under their troops, so nobody is dragged, and no slot moves faster than 85% of
  its troop's speed. A formed group given a new order keeps every troop in the
  same place within the shape, so a march or a wheel never reshuffles the ranks.
  A turn of more than 135° makes the troops about-face in place instead of
  swinging the whole line round. If any troop's path would cross ground it cannot
  stand on (a river, a wall), the group falls back to reforming at the
  destination.

Shaped orders prefer each troop's own route as long as it stays close to direct
(at most 1.35 times the straight line plus 2 m), so a few trees do not funnel the
whole army through one corridor.

Several rules keep a formation honest after it arrives:

- **Cohesion is measured, not assumed.** Every 0.35 s the runtime checks which
  troops are actually on their slots (within 1.35 × spacing, facing within 4°).
  At cohesion 0.45 or below the formation is _disrupted_, and disrupted troops
  take more damage. A formed army fights better than a mob.
- **Idle troops walk back.** A troop shoved off its slot, or left out of place
  after casualties made the group replan, is sent back after standing idle for
  two seconds. It gets two tries; a slot that stays blocked is given up rather
  than retried forever.
- **A formation never pulls a fighter out of a fight.** Troops with an attack
  target or a melee lock are left alone.
- **Any other order releases a troop.** A plain move, an attack, stop or patrol
  takes the troop out of its formation. Before this rule, a troop sent to attack
  was later walked back to its old slot, and an army split in two.
- **A troop belongs to one group.** Joining a new formation clears its slot in
  the old one; otherwise two groups shuttled it back and forth.
- **A new shape drops the old shape's manoeuvre.** Switching from crescent to
  Line no longer keeps the crescent's yielding offsets.

Three movement faults used to break shapes after a correct plan. A new order
inherited the last order's requested goal, so a troop arriving at its new slot
walked back to its old one. Group lanes were offset across the corridor's last
leg, so a broad line filed through in single file. And the old manoeuvre
survived a change of intent. All three are fixed and covered by tests, which is
a reminder that a formation that looks wrong in play is as often a movement bug
as a planner bug.

## The player's controls

The formation panel lists the intents your selection can form, with a pictogram
for each and a sentence on what it is for. You can tune frontage, depth and
spacing, choose a strong flank, put missile troops in front, behind or out as
skirmishers, and decide how mixed-nation armies are handled. The panel keeps the
same size while you hover over options or a warning appears, because it is
anchored to the bottom of the screen and every resize made it jump. After
placement, a badge on the group shows its intent, phase (reforming, formed,
disrupted, traversing, arrived) and cohesion, so you can see whether the army
actually formed.

A single troop can be placed and faced with the same drag without becoming a
one-troop army formation.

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

When something looks wrong, find the layer first:

| Symptom                                     | Look at                                                                                   |
| ------------------------------------------- | ----------------------------------------------------------------------------------------- |
| Soldiers wrong inside one troop             | its layout profile, the doctrine variant, traversal or Defence Mode state                 |
| Troops wrong within the army                | role tags, intent, options, the local layout, the ground fit                              |
| Right in the preview, wrong after the march | movement policy, the morph, blocked slots, the troops' movement goals against their slots |
| Combat and rendering disagree on a soldier  | the shared soldier anchors and living slots                                               |
