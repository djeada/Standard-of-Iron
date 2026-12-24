# Maps, Missions and the Campaign

Every battle in Standard of Iron happens on a map, and most of them inside a
mission: a map with a purpose, a cast and a clock. This document covers how the
ground is made, what lives on it, how a mission turns a battlefield into a
scenario, and how the eight missions of the campaign fit together.

## Maps

A map is a JSON file in `assets/maps/` describing a battlefield: the grid size,
terrain features (hills, flats, mountains, rivers, lakes, forests), roads and
bridges, structures and spawns, world props such as trees, boulders and ore,
and the environment (biome, light, weather, fog). It also records where the
camera starts and which ground each player has already scouted.

**What a skirmish offers.** The maps that `assets/data/skirmish_maps.json` names, in
that order, and no others. The first one is preselected, so the list runs from the
plain two-player field to the six-camp maps.

**Coordinates.** Map JSON uses _grid_ coordinates by default: `x` and `z` run
from 0 to the grid size, and each cell is `tile_size` metres. Maps marked
`coord_system: "world"` use metres from the centre instead. World props stay in
grid space even after loading, so every consumer converts them before use.
Forgetting to has caused real rendering bugs.

**Bodies and models must agree.** An object authored on a map becomes a body on
the ground and a model on the screen, and the two have to match. Prop footprints
come from `world_prop_ground_half_extents()`, building bodies from the building
collision registry, and `prop_model_footprint_test` holds the models to them.
Trees are the deliberate exception: a pine blocks only its stem, so a forest stays
walkable, while its crown is drawn full size.

**Farmland.** A map can mark tracts of worked country with a `farmland` list:
rectangles in metres, each with a centre, a `width`, a `depth` and a `rotation`.
The renderer cuts a tract into plough strips and gives every strip a crop:
ripe wheat, green corn, ploughed fallow, vines, garden beds or pasture, with
cart tracks and grass baulks between them. The ground is painted to match and
the grass layer grows what stands there, so corn waves in the wind and vines
stand in their rows. Farmland is scenery only: it blocks nothing, it yields to
roads, hills and buildings, and it is kept in a save. Rome and Carthage get
theirs from `scripts/author-city-countryside.py`.

**Sky and lamplight.** A map's `environment` block can set `cloud_cover`, the
fair-weather cloud its sky never drops below; rain and storms add to it. After
dark every settlement lights itself: lamps stand along its streets and at the
foot of its walls, each household lighting up at its own moment of the dusk,
and the rooms behind dark windows glow. None of this is authored per map.

### Raised ground

A `hill` is a plateau with slopes and authored entrances, and its `shape` gives
it a tactical footprint:

- `blob` (the default), an organic mound;
- `corridor` (alias `ridge`, `wall`), a straight ridge;
- `arc` (alias `crescent`, `horseshoe`), a curved bank, which with `taper`
  becomes a crescent;
- `elbow`, two arms at an angle;
- `ring` (alias `crater`), closed or with a gap;
- `path`, a band traced through points;
- `mask` (alias `painted`), exact cells painted in the editor.

A tapered 100° arc wrapped round a barracks with its ramps on the protected side
makes a corner keep. Slopes are impassable and entrances are forced open, so
hills are climbed by their ramps (see
[PATHFINDING_ARCHITECTURE.md](PATHFINDING_ARCHITECTURE.md)). Ground is labelled
a hill only where it is actually lifted half a metre or more.

A `flat` is a terrace: a raised ellipse with a soft edge and no rim, approachable
from any side. With `"raise": true` it can only lift terrain, so terraces stack
cleanly.

A `mountain` is a range nobody walks on. It is a ridge line of peaks and saddles
whose faces fall to its foot, and it blocks only where it has visibly risen, so
the gravel fans at its base stay open ground.

Mountains, the flanks of hills and the peaks beyond the map's edge are all carved
by one erosion rule, `Erosion::gully_relief` in `game/map/terrain_erosion.h`. It
draws ribs and gullies straight down each slope and branches finer ones off them,
from the position alone, so a map is carved identically on every machine and
nothing is simulated. A hill's crown and ramps are left out of it: what can be
walked on is decided by the authored shape, never by the weathering.

### Things on the ground that do something

- **Rockfall.** Every hill ramp that climbs at least 1.5 m gets a stone cache at
  its crest: a pile of boulders behind a timber crib. Whoever holds it can roll it
  down onto troops climbing the ramp, as the Allobroges did to Hannibal's column
  in the Alps. The men on the slope are warned when an enemy puts his shoulder to
  it. A map whose story has no such stones, like the Rhône, sets
  `"hill_rockfall_caches": false`. Maps can also stage traps that fire by
  themselves when an enemy enters a kill zone. Boulders are simple physics: they
  roll down the slope as a solid sphere would, fly where the ground falls away,
  bounce on landing, and crush what they meet.
- **Rafts.** A raft is a log platform on a guide rope across a river, carrying
  one unit at a time. Elephants ride it too, only siege engines stay ashore.
  Select troops near either landing and choose _Cross by Raft_. The Rhône
  crossing of 218 BC is built around them.
- **Cursed gold veins** and **magic shrines** are props that become capturable
  places at runtime (see [ECONOMY.md](ECONOMY.md) and the Iron Sepulcher below).
- **Undead zones** wake the dead (below).

### Crossings and contested ground

At Ticino, follow the track south from the main road to cross both streams
on the way to the hamlet. The other ford runs through the poplars below the
eastern bridge. At Trebia, the central track passes the willows and the
eastern track skirts Mago's gully. Both lead into freezing water. At Cannae,
Capua and Zama, the narrower roads mark a way around the bridge queues.
The ford's depth, speed and exposure still apply on a marked route.

On skirmish maps, count the walk from each player's barracks to what he fights
for: the nearest cursed gold vein, the nearest neutral barracks and the nearest
wood. The Two Fords puts a vein beside each crossing. Frostmere Basin and
Sunbaked Terraces repeat the sites around the basin and terraces. Amber Delta
has two veins on each bank and a ferry house beside every camp. Copper Canyons
puts three veins between the six camps at the inner crossings, so neighbouring
camps compete for the same gold.

When moving a site, run
`MapSkirmishReachabilityTest.StartsHaveComparableRoutesToWhatTheyFightFor` in
`simulation_tests`. It traces light infantry routes across the navigation grid
and allows the longest march to the nearest site to be up to 25% longer
than the shortest. Check the actual capture sites too with
`CursedGoldVeinSystemTest.EveryShippedVeinStandsOnClearGround`.

### Wildlife

Battlefields are inhabited. **Sheep** graze in pastures, drift and regroup, and
flee as a herd from wolves and armed men. **Wolves** prowl the edges of forests,
stalk, hunt in packs that surround their quarry, and retreat when outmatched.
Some missions release scheduled wolf packs, and wolves can pass through forest
where cavalry cannot. **Birds** cross the sky in flocks and burst away from
fighting.

Sheep and wolves are ordinary neutral entities with health and positions,
driven by their own small "nature AI" (`game/wildlife/nature_ai.*`) rather than
the faction AI. Wildlife is never a vision source, so it cannot scout for anyone,
and birds are drawn only over ground you can currently see, so a startled flock
cannot give away a hidden army. Animals think on staggered timers, and those far
from the camera think less often. A map can author pastures and wolf ranges
explicitly; otherwise they are placed from the map's own terrain.

## Making maps

- **The generator** (`scripts/soi-mapgen.py`) turns a seed, a preset and a few
  parameters into a complete, playable battlefield. It first draws a tactical
  skeleton (which edge each side starts from, three to five sectors, lanes and
  chokepoints between them), then authors terrain, rivers, roads, forests,
  settlements and spawns in a fixed order of stages. Every generated element is
  tagged with the stage that made it, so one stage can be rerolled while others
  stay locked. A map records how to reproduce itself. The editor's Generator tab
  runs the same command, and a soak mode cycles hundreds of seeds and reports the
  failures.
- **The map editor** (`tools/map_editor`) has three workspaces: the campaign's
  strategic world, battlefields, and missions. Painting a hill, placing a
  wildlife range and checking the road network (roads, bridges and fords as one
  graph) all happen there. The [canvas benchmark](../tools/map_editor/CANVAS_BENCHMARK.md)
  measures selection and redraw time on dense generated maps.
- **[Inspect Path](MAP_EDITOR.md#check-a-route)** uses the draft's runtime
  terrain and structures in an isolated session. It compares light and
  heavy ground routes using the game pathfinder and rejects partial paths.
  Run `build/bin/tools_tests --gtest_filter='Walkability.*'` to check the
  fixtures and the two-click interaction.
- **Command-line review.** `map_cli` inspects and edits maps without losing
  anything on save. `scripts/map-plan.py` and `scripts/map-meander.py` lay out
  towns and rivers. `scripts/fix-map-prop-overlaps.py` audits authored placement
  for nine kinds of defect (bodies overlapping, canopies overlapping, bodies
  on roads, in water, on too steep a slope, blocking a ramp, and roads that run
  into water without a bridge or ford, through a wall without a gate, or over
  ground nobody can walk). A mountain given only a radius becomes a ridge a
  third longer than that, turned towards its nearest neighbour. Beside a pass,
  write its `width`, `depth` and `rotation` instead.
  Buildings are measured at the size the
  engine draws them, turned as they stand, and lakes at their authored shape.
  For the ground-shape checks it asks the engine itself (`tools/terrain_probe`)
  for the surface it builds, because approximating hills in a script got it
  wrong.
- **Placement is held at zero.** A pull request that changes a map is audited on
  the maps it changes, and extended validation audits all of them. There are no
  count allowances; a contact that is meant (abutting walls, a road arriving at
  a door, plaza paving tagged `"plaza": true` and the pool in it, a wall carried
  over a brook) is a geometry rule in the script. `--report` lists each finding
  with its map, object and position, `--json` writes them out, and the editor's
  Problems panel runs the same audit on the open map with **Check placement**.
- **A bridge runs from bank to bank.** The game draws a bridge where the map
  writes it, and a river wanders off its written line by up to a few metres. So
  `scripts/fix-map-bridges.py MAP` works from the water as it is drawn: it turns a
  bridge square to its two shores, puts both ends on dry ground over the whole
  width, slides it along the river when a bend, a second stream or a building is
  in the way, and lays the roads to its new ends. A bridge that is right stays
  untouched. `--check` reports instead of repairing; it takes a second for all maps
  and needs no build, so CI runs it on every pull request. Run it after moving a
  river, a bridge or a road.
- **Skirmish roads are authored as plans.** A road exists to join places: a
  camp's door, a hamlet or shrine, a farm, a bridge or ford, a wood, or the edge
  of the map. Each of the six skirmish maps has a plan in `scripts/road_plans/`
  that lists its routes, the places each one names and why it exists.
  `scripts/author-map-roads.py PLAN --write` finds each path over the heightfield
  the engine builds, gives it a width by rank (highway, road, track) and, on a
  symmetric map, lays the matching road for every other player.
  `scripts/audit-map-roads.py` then fails on a road over ground nobody can walk,
  a second network, a camp or landmark with no road, a loose end, a gap at a
  bridge or anything standing in the road. The simulation tests hold the same
  rules, including a heavy body being able to stand on every step.
- **The two capitals are generated.** The scripts in
  `tools/map_editor/plans/generators/` write `rome.ops.json` and
  `carthage.ops.json` (build output, not committed), `map_cli new` and
  `map_cli apply` build the map, and the repair finishes it:
  `fix-map-prop-overlaps.py MAP --surface require --max-travel 6
--max-travel-structure 10 --drop-unplaceable --drop-crowded-buildings`.
  Run it on a copy and read what it removed before replacing the shipped map,
  which also carries edits made in the editor.

## The strategic world

Above the battlefields sits the campaign map: fifteen provinces of the western
Mediterranean, finer named districts inside them (the Alps, Apulia, Campania),
towns and camps, the roads between them, and the armies on those roads. One
versioned file describes it. Armies march at speeds calibrated against the
ancient sources (a road is faster than a mountain pass), and they need a supply
line to a friendly town or camp with food. When two hostile armies meet, the
world suggests where the battle is fought, at the first pass or crossing on the
attacker's route, and that becomes a battlefield. Campaign events change the
world through effects that apply once and report any that fail. `validate_world`
runs on every edit in the editor, in the content validator and in tests.

## Missions

A **map** says where things physically are. A **mission** says what the scenario
asks of them. A mission file in `assets/missions/` names its map and adds:

- **the player's setup**: nation, colour, starting troops (with positions,
  behaviour, patrol routes), buildings and resources;
- **the opponents** (`ai_setups`): nation, team, strategy, posture, personality,
  their starting forces, and their **waves**. An opponent raises no further men
  unless his setup says `"economy": true`: what the mission places is all he has;
- **objectives**: victory and defeat conditions, optional objectives and stages;
- **events and commander messages**: what happens and who says what when.

Commanders are not placed by the mission. They are spawns on the map, so the map
and the mission can never disagree about where Hannibal is standing.

**Waves** are authored reinforcements. Each has a timing, a composition (a
mixture of troops, or a named archetype from
`assets/data/waves/archetypes.json`), one or more entry points, a warning, and a
trigger: either on a _timed_ schedule, or _after the previous wave was cleared_
plus a breather (25 s by default, with a 15 s warning). What the author writes
is what marches at Normal; the difficulty the player chose scales the wave once,
as a whole. The game announces every wave itself, so an event should not. Wave
troops belong to the AI's assault behaviour and march regardless of their
owner's posture, so a mission can keep an opponent defensive inside its walls
while its reinforcements come for you.

**Objectives** are declarative: `destroy_all_enemies`, `survive_duration`,
`survive_waves`, `capture_structures`, `control_structures`,
`accumulate_resources`, `eliminate_commanders`, `clear_undead_zone`,
`purify_shrine`, `survive_undead_wave`, `escort_convoy`, `lose_convoy` and
`sepulcher_overrun`. They
translate into the runtime rules described in
[COMBAT_SYSTEM.md](COMBAT_SYSTEM.md#winning-and-losing). `victory_mode` says
whether any rule or all of them must be met. Optional objectives use the same
conditions but only feed the objectives panel. A mission that produces no
recognised victory rule falls back to barracks elimination, with a warning.

**Stages** use the same words to lead the player through the battle: the first
one that is not done yet puts its marker on the map. Whatever a victory asks for
must also be a stage, or the player runs out of markers before the battle ends.
A stage of type `capture_structures` with a `target` asks for the camp at that
place, so camps may fall in any order. Without a target it counts captured camps.
A purified shrine of the dead is nobody's camp and counts for neither.

**Commander messages** give the battle a voice: the enemy's taunts, an ally's
request, a warning before a wave. They are rationed so a match with many
commanders is not a wall of chatter: only a couple of openings play, generic lines
keep a minimum gap, and replies to something you did always get through. You can
ask allies to defend or attack a building from its inspect card. Messages are
presentation only; they never decide an objective.

The **tutorial** is an ordinary mission with a guide on top: steps whose
completion is read from the world, saved with the match so a reload resumes
where you were.

### The Salt Road

Beacon Post has lit both fires in daylight. Fever has reached the garrison.
Marcellus must get two of three wagons through the gate. The wagons carry
grain, medicine and tools. Saving all three completes the optional order.
Losing Marcellus or a second wagon ends the mission.

The column halts at the Broken Arch, the Olive Terraces and Beacon Rise.
Each stop begins its own ambush. Clear the attackers and the tool crew
restores up to 30% of maximum health to the most damaged surviving wagon.
Losing the tools ends repairs. The alternative is to move Marcellus to the
marked fire once the last group of raiders arrives. Hold for six continuous
seconds to send the drivers on. Leaving the fire resets the signal. Surviving
raiders can chase the rear wagon, and there is no repair on departure.

`convoy.route` supplies the stops and their signal positions. Waves and
reinforcements refer to them by `convoy_checkpoint`. A road patrol, the
post reserve and the gate watch come to help at successive stops. The gate
opens for the carts and the delivery point is inside the yard. The verdict
reports what the garrison received and what it will have to do without.

## The Iron Sepulcher

The dead do not have an economy or a seat at the table. They come from **undead
zones** authored on a map: dormant barrows that wake when someone comes near.

- A zone raises a **garrison**, by default two skeleton swordsmen, a skeleton
  archer and a grave priest, or whatever waves the map authors, which can grow
  stronger after each one is cleared.
- **Guardians defend; they never march.** Each authored wave guardian stands at a
  post on a ring around the zone and is leashed to it.
- Every zone has exactly one **shrine**, placed by the game, never by the map.
  The shrine is the zone's anchor: capture it or destroy it and the garrison
  breaks. Every guardian falls, no more waves rise, and the zone pays its
  **clear reward** in resources that never count as harvested. Each resource
  rolls within a quarter either side of the authored amount, from the match seed,
  and the purification message tells the winner what was recovered.
- On skirmish maps and Sepulcher missions, active shrines also **recruit** the
  Iron Sepulcher roster at zero resource cost (~3 minutes per regiment), blight
  the surrounding ground and trees within their territory (respecting fog of
  war), and send expeditions of recruited dead to capture nearby barracks and
  convert them into new shrines. Capturing or destroying a shrine stops its
  recruitment and sends a restorative purification pulse over the ground. A
  stronghold the dead converted gives up 45–75 gold and 30–50 iron the first time
  it is purified, and nothing if it is lost and taken again.
- A zone can fill its ground with a thin haze, and announces when it wakes, when
  a wave rises and when it is cleared.
- A broken shrine also gives up one **weapon** for the commander, drawn from the
  `iron_sepulcher_shrine` loot table in `weapons.json` and reserved for the side
  that broke it. The draw follows the match seed, so it survives reloads and
  replays. See [COMBAT_SYSTEM.md](COMBAT_SYSTEM.md#the-commanders-weapons).

Clearing a zone is a strategic choice: a hoard that finances the next push, at
the price of a fight you did not have to take. Missions can also field the dead
as an ordinary opponent with waves, as at the Sepulcher Bridge.

### Iron Sepulcher Watch

The second standalone mission opens at a lantern-lit camp under
`sepulcher_night`. A man Fabius buried last winter answers the midnight
roll call. Take the waystation to find out who is behind the door.

The company follows Fabius. To win, defeat both risings at Barrow Field
and purify the Iron Sepulcher. The high road leads straight north.
The detours change the fight at the shrine.

- Purifying the Old Graveyard cuts two archers from the Sepulcher's forces.
- Purifying the Sunken Necropolis cuts two priests.
- Taking one of four outposts or clearing a defended zone can add survivors
  to the company. If the dead hold three posts at once, the road home falls.
  Losing Fabius or leaving him alone without a barracks also ends the watch.

The watch display tracks the rising, the remaining defenders, the outposts
and the distance to the chosen target. The next-target action cycles through
the orders. Its default key is **O** and can be rebound in Settings.

A squad's `source_zone` links it to a shrine. Purifying the source prevents
that squad from rising in a future wave. Troops already in the field stay in
the fight. `player_setup.reinforcements` uses `on_capture` and
`on_zone_cleared` to add survivors. The `min_count` of `sepulcher_overrun`
counts simultaneously converted posts.

## The campaign: the Second Punic War

The campaign follows Hannibal from the Rhône to Zama, playing Carthage against
Rome. Each mission's Goal column describes the structure of its victory, and a
test reads every mission's conditions to keep the column honest.

| #   | Mission                  | Region           | Player base | Goal      | What it asks of you                                         |
| --- | ------------------------ | ---------------- | ----------- | --------- | ----------------------------------------------------------- |
| 1   | Crossing the Rhône       | transalpine_gaul | none        | Offensive | Coordinate the crossing with Hanno and seize two camps      |
| 2   | Crossing the Alps        | alps             | barracks    | Economic  | Protect builders until all three road quotas are met        |
| 3   | Battle of Ticino         | cisalpine_gaul   | barracks    | Offensive | Choose between intercepting scouts and riding for the camps |
| 4   | Battle of Trebia         | cisalpine_gaul   | barracks    | Defensive | Hold the fords and turn the crossing with Mago’s ambush     |
| 5   | Battle of Lake Trasimene | etruria          | barracks    | Offensive | Close both ends of the lake road within twenty minutes      |
| 6   | Battle of Cannae         | apulia           | barracks    | Offensive | Contain a paired assault while keeping a river reserve      |
| 7   | The Campanian Vigil      | campania         | barracks    | Defensive | Rebuild between assaults and protect the market district    |
| 8   | Battle of Zama           | carthage_core    | barracks    | Both      | Take four camps while surviving two supernatural attacks    |

**Offensive** means taking ground, **Defensive** holding it, **Economic**
delivering harvested materials (only the Alps), **Both** taking and holding (only Zama).

A few design choices run through the whole campaign:

- **The Rhône is the only mission without a barracks.** You land with a small
  force and a stretch of palisade, so victory comes from occupying two Roman camps
  with support from Hanno. One early scouting wave threatens the rear.
- **A nation dies with its commander.** Every mission requires eliminating the
  enemy commanders, and when one falls, his nation's barracks turn neutral, its
  works come down, its troops leave the field, and any waves it had not yet sent
  stand down. Beheading an army is the shortest road to victory, which is why an
  enemy commander belongs inside his camp, not at a lightly guarded post.
- **Gold hires, it does not levy.** A field camp holds few citizens, and only a
  mercenary camp takes silver, so every campaign map gives the player one. The purse
  and the pay for each broken wave turn into warbands there.
- **Only Trasimene can be lost to the clock.** Every other timer is optional or
  part of a wave schedule.
- **Pressure arrives two ways.** Six missions use timed waves you can learn and
  plan around. Trebia and the Campanian Vigil, the two survival missions, add
  waves that come only after the last was cleared, so they cannot simply be
  outrun.
- **A battle opens on the army.** The camera starts close enough to recognise the
  line drawn up around Hannibal. At Cannae, Ticino and Zama a few skirmishers,
  taken out of the later waves, set out in the first 35 s, so the first fight
  comes within about a minute. The defences at Trebia and Campania keep their
  preparation time instead.
- **Weapons carry over.** What Hannibal wins in a mission, from a fallen Roman
  commander or a broken shrine, is banked in the campaign's armoury when the
  mission is won and is in his pack at the start of the next one. A mission
  that hands out its own kit sets `"campaign_armoury": false`.
- **Every mission has a dead zone worth taking**, every sanctuary a warden or
  two, a sheep pasture worth a detour and a wolf range in the woods.

### History underneath

See the [mission inventory and source notes](BARCID_SCENARIOS.md) for the design of each battle.

The campaign is an altered history, and every mission's `historical_context`
says plainly which is which. The real part follows Polybius (book 3) and Livy
(books 21-22 and 30): the Volcae on the far bank of the Rhône and the elephants
rafted across, the Allobroges rolling stones onto the column in the Alps, the
cavalry fight at Ticino, Sempronius wading the freezing Trebia, the mist over
Trasimene, the crescent at Cannae, Scipio's lanes for the elephants at Zama. The
camps, the extra crossings and the Iron Sepulcher are the game's own.

Hannibal is the only commander on the player's side; his officers (Hanno, Mago,
Maharbal, Hasdrubal) appear in the briefings and through their detachments. An
enemy historical commander, such as Scipio at Ticino, takes over his owner's
single commander spawn. Gallic and Iberian allies are authored per unit and can
appear under Roman control to represent independent local opposition.

### Tuning the campaign

Each mission's `difficulty_modifier` rises from the Rhône to Zama and drives the
star rating on the war table (`ui/qml/ScenarioChallenge.qml`). It describes how
hard the mission is as written and never scales a force; the player's chosen
difficulty does that (see [AI_ARCHITECTURE.md](AI_ARCHITECTURE.md#difficulty)).
Every region named by a mission must exist on the war table, every mission has at
least three defeat conditions, and when what a mission is _for_ changes, its
`teaching_goal` and the last column of the table above change with it.
