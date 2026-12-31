# Maps, missions and the campaign

The road through Beacon Pass is always there. The wagons, the raiders
waiting at the Broken Arch and the order to bring two wagons home belong
to [The Salt Road](#the-salt-road). Open the
[battlefield](../assets/maps/map_salt_road.json) and the
[mission](../assets/missions/the_salt_road.json) side by side to see
where the terrain ends and the scenario begins.

A campaign adds a third file. [The Barcid Road](../assets/campaigns/second_punic_war.json)
sets the order of eight missions, places them on the strategic map and
supplies the text between battles. To build a battlefield of your own,
start with the [map editor](MAP_EDITOR.md).

## Maps

A battlefield in [assets/maps](../assets/maps/) describes the grid,
terrain, roads, bridges, props, structures and spawns. It also sets the
biome, light, weather, fog, initial camera position and areas each side
has already scouted.

The [map catalogue](../game/map/map_catalog.cpp) reads the built-in
skirmish list in the order given by [skirmish_maps.json](../assets/data/skirmish_maps.json).
It loads local exports separately under My Maps. Adding a JSON file to
the source directory alone will not put it on the built-in list.

### Generating a skirmish map

Choose **New Map** at the bottom of the Skirmish battlefield list. Pick a
size, biome and landscape, then set the number of players and neutral
barracks. Every player starts with one barracks. For example, four players
and two neutral camps give you six bases to choose from. The spare camps
are up for capture.

Click a numbered red circle in the preview to pick your starting camp.
You can also use Tab and Space. The gold ring marks your choice. Each
starting camp has harvestable trees, stone, iron and gold nearby. Gold
diamonds mark cursed gold veins. White squares mark neutral barracks.
Play and Observe leave those barracks open for capture by default.
You can still change base assignments in the lobby.

Pick a landscape for the kind of fight you want.

- **River** has three bridges between opposing banks.
- **Twin rivers** puts neutral camps on a central strip of land. Four
  bridges lead to its supply road. Hold the crossings or race for the camps.
- **Mountain pass** splits the road around a ridge. The first two neutral
  forts overlook the passes. Extra camps sit in the foothills.
- **Lakes** and **Highlands** put the armies on a loop with room to flank.
  Lakes narrow the approaches while hills offer higher ground.

Choose **Random** for either the biome or landscape to let the seed decide.
The preview shows the result. Change the woodland density or try dawn,
midday and sunset on the same terrain.

Use **Reroll** to try another seed. The buttons beside the seed field step
back and forward through recent seeds with your current settings. Use
**Copy seed** to keep the number. To recreate the map, use the same settings
and paste the seed into the field. Nothing is written while you browse.

Choose **Pin map**, then try another seed or change the settings. **Swap
maps** switches between the two previews, restoring each one's settings,
starting camp and seed history. The pin lasts while this Skirmish screen
is open. **Unpin** releases it.

Choose **Generate** to save the displayed battlefield and adjust the roster
before starting.

Each distinct map is saved under **My Maps** on this computer. Keep its file
if you want to watch a recording later. Generating another map leaves the
earlier one in place. These local maps are for Skirmish and Observe. LAN
matches still use the shared list of built-in maps.

### Coordinates and footprints

Beacon Pass is 128 cells wide and 82 deep. Its `tile_size` is one metre.
Grid coordinates use `x` and `z` measured from the edge of the map.
A map marked `"coord_system": "world"` uses metres relative to the centre.
World props retain grid coordinates after loading, so convert them when
you need a world position. Test a non-unit tile size to expose accidental
double conversions.

An object on the map has both a model and a collision footprint.
`world_prop_ground_half_extents()` supplies the prop dimensions. The
building collision registry supplies building dimensions. A tree is a useful
exception to matching the visible outline. Only the trunk blocks movement,
so troops can pass beneath the crown.

A `farmland` entry is a rectangle in metres with a centre, `width`,
`depth` and `rotation`. The renderer shares it out into whole plots of ripe
wheat, green corn, ploughed fallow, vines, garden beds or pasture, with cart
tracks and grass baulks between them. The plots follow the rectangle's own
edges, and a small rectangle is a single plot. A map can have up to 16. The ground is painted to match and
the grass layer grows what stands there, so corn waves in the wind and vines
stand in their rows. Farmland is scenery only: it blocks nothing, it yields to
roads, hills and buildings, and it is kept in a save. Rome and Carthage get
theirs from `scripts/author-city-countryside.py`.

In the `environment` block, `cloud_cover` sets a minimum for fair weather.
Rain and storms can increase it. At dusk, individual homes light up at
different times. The renderer also places lamps along streets and walls.

### Raised ground

A `hill` has a plateau, slopes and authored entrances. Its `shape` sets
the footprint. Use `blob` for an organic mound, `corridor` for a ridge,
`elbow` for two arms at an angle and `arc` for a curved bank. A `ring`
can enclose a position or leave a gap. Use `path` to trace a band through
points, or `mask` to paint individual cells. The loader also accepts
`ridge` and `wall` for a corridor, `crescent` and `horseshoe` for an arc,
`crater` for a ring and `painted` for a mask.

A tapered 100° arc wrapped round a barracks with its ramps on the protected side
makes a corner keep. Slopes are impassable and entrances are forced open, so
hills are climbed by their ramps (see
[pathfinding](PATHFINDING_ARCHITECTURE.md)). Ground is labelled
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

### Rockfalls, rafts and capturable sites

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
- **Boats and ships.** Every dock gets a vessel when the map loads. The rules in
  [harbour.h](../game/map/harbour.h) give it a merchantman or a galley where one
  fits and a rowing boat elsewhere, always clear of the banks, bridges, quays and
  other hulls. A commander can [take a boat out](COMBAT_SYSTEM.md#riding).
- **Cursed gold veins** and **magic shrines** are props that become capturable
  places at runtime (see [the economy](ECONOMY.md) and the Iron Sepulcher below).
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

The [map editor](MAP_EDITOR.md) lets you paint terrain, place wildlife
and check a road network. For a route across a river, try
[Inspect Path](MAP_EDITOR.md#check-a-route) before and after placing a
bridge. The preview loads the draft terrain and structures into an isolated
session and compares light and heavy ground routes. Run the
[walkability tests](../tests/tools/map_editor_walkability_test.cpp) from
the repository root to reproduce these cases.

```sh
QT_QPA_PLATFORM=offscreen build/bin/tools_tests --gtest_filter='Walkability.*'
```

For changes to the editor itself, see its
[architecture](../tools/map_editor/ARCHITECTURE.md) and
[canvas benchmark](../tools/map_editor/CANVAS_BENCHMARK.md).

### Generating and checking terrain

The [generator](../scripts/soi-mapgen.py) starts from a seed and a preset.
It chooses starting edges, sectors and lanes before placing terrain, rivers,
roads, forests, settlements and spawns. Each element records which stage
created it. The editor can rerun a stage while keeping others fixed.

Use `map_cli` for scripted changes, `scripts/map-plan.py` for towns and
`scripts/map-meander.py` for rivers. Two checks catch different classes
of placement errors.

- The [placement audit](../scripts/fix-map-prop-overlaps.py) checks objects
  against each other, roads, ramps, slopes and water. It uses the engine's
  terrain probe for ground shape and accounts for rotation. A mountain
  given only a radius can become an elongated ridge. Near a pass, specify
  `width`, `depth` and `rotation` to keep the route open. Use `--report`
  to locate a finding or `--json` for machine-readable output. The editor
  exposes the same audit through Check placement.
- The [bridge check](../scripts/fix-map-bridges.py) uses the water as drawn.
  A river can wander several metres from its authored line. Run
  `python3 scripts/fix-map-bridges.py --check` after moving a river, road
  or bridge. In repair mode the script can move and rotate a bridge to put
  its full width on dry banks and reconnect the roads. Review the diff
  before keeping a repair.
- The terrain audit in the map editor and `map_cli` lists docks that have no room
  for a boat (`docks.no_berth`). Move such a dock to the edge of deep water, away
  from bridges. A dock that is only shut in by its neighbours' ships is fine.

A pull request checks placement on the maps it changes. Extended validation
covers all maps. Intentional contacts such as adjoining wall sections are
handled as geometry rules in the audit.

### Roads and cities

Each of the six built-in skirmish maps has a plan in `scripts/road_plans/`.
Routes connect camps, crossings, resources and landmarks.
`scripts/author-map-roads.py PLAN --write` follows the engine heightfield,
assigns widths and mirrors routes for symmetric maps.
`scripts/audit-map-roads.py` checks for disconnected networks, gaps at
bridges, isolated camps, blocked roads and loose ends.

The capital generators in `tools/map_editor/plans/generators/` produce
`rome.ops.json` and `carthage.ops.json`. Use `map_cli new` and
`map_cli apply` to build a draft. The final placement repair can remove
objects, so run it on a copy and compare the result with hand edits on
the shipped map.

```sh
python3 scripts/fix-map-prop-overlaps.py MAP --surface require --max-travel 6 \
  --max-travel-structure 10 --drop-unplaceable --drop-crowded-buildings
```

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

Start with `map_path` in the [mission file](../assets/missions/the_salt_road.json).
The [loader](../game/map/mission_loader.cpp) reads `player_setup` and
`ai_setups` for nations, teams, starting forces and resources. The map
supplies the commander spawns. An opponent can have a strategy, posture,
personality and scripted reinforcements. Set `"economy": true` in its
setup to allow it to raise more troops.

The [wave director](../game/mission/mission_wave_director.cpp) calculates
when a wave is ready. Some waves arrive at a fixed time. Others wait
until the preceding wave for the same opponent is clear and a grace
period has passed. A capture, a cleared zone or a convoy checkpoint can
also trigger a wave.

In [Four Bouts in the Colosseum](../assets/missions/colosseum_duels.json),
you start in direct control of Scipio. Hanno brings a spear and Hasdrubal
a bow. Hannibal brings a sword and two elephants, each through a gate of its
own. In the last bout the dead rise from the sand: ten swordsmen, five
archers and three grave priests. You have twelve seconds or a little more
between bouts to pick up a weapon or spend a skill point. A field dressing
restores up to half your maximum health. With the default bindings, press T
to lock on, C to change the camera distance and G near a fallen weapon to
pick it up. See [guarding and countering](COMBAT_SYSTEM.md#guard-dodge-and-stamina).

![Scipio faces an African war elephant as it comes through its gate in the third bout](screenshots/colosseum.webp)

The stands are no refuge, and neither is a gateway. Climb the wall and your opponents climb after you,
or shoot at you from the sand. Leave the arena over the top and they follow
you out, then come in again by the nearest gate once you go back. Should the
dead win the last bout, watch what they do next.

On the [arena map](../assets/maps/map_colosseum.json), `"arena_games": true`
fills the stands and flies the pennants. [The audience](../render/entity/colosseum_crowd.cpp)
is drawn with the same civilian models as the people in the streets, and
the graphics preset decides how many seats are taken. Watch the section
closest to a strike react first. The crowd roars at the first hit and
again when a fighter drops to a quarter of his health. When a challenger
falls, the spectators shower the sand with petals. The city of Rome keeps
its usual smaller audience outside the games.

The biome's `ground_type` of `arena_sand` lays raked sand and keeps grass,
stones and puddles off it. Use it for any other yard where people fight.

The `duel` trigger calls a bout at the marked entrances, even in plain
sight. Give each bout a distinct `phase` and use the same opponent for the
series. The first uses `timing`. Each later bout waits `grace_seconds` after
the last fighter of the one before it falls. Difficulty cannot add extra
fighters, and a retreating champion still has to be beaten.

A bout has one commander at most, and he comes first in the `composition`.
Company can follow him, or fight without him. Every group takes the entry
point with its own number, and a gate there opens for it and closes once it
is on the sand. Troops marked `"lone": true` come as single fighters instead
of squads. For anybody in the wave, `health` and `damage` set how long he lasts
and how hard he hits. Upgrades and auras leave that `damage` alone. How a
commander then fights is described under [champions](COMBAT_SYSTEM.md#champions).

A wave can list troops directly or name a [built-in archetype](../game/map/wave_archetype_catalog.cpp).
For example, `probe` supplies four swordsman units and two archer units.
The optional overlay at `assets/data/waves/archetypes.json` can extend
the catalogue. Difficulty scales the wave as a group. The game announces
incoming waves, so a separate announcement would repeat the warning.

The [victory rules](COMBAT_SYSTEM.md#winning-and-losing) combine conditions
according to `victory_mode`. In [the Rhône crossing](../assets/missions/crossing_the_rhone.json)
the player must capture two barracks and eliminate the enemy commanders.
In [Hannibal ad Portas](../assets/missions/hannibal_ad_portas.json)
either surviving five assaults or destroying the enemy force wins.
Optional objectives appear in the panel without changing the verdict.

The first unfinished stage places a marker on the map. Give each required
objective a stage so the player still has a marker for the final task.
A stage of type `capture_structures` with a `target` asks for the camp at that
place, so camps may fall in any order. Without a target it counts captured camps.
A purified shrine of the dead is nobody's camp and counts for neither.

The game spaces out generic commander messages and limits the opening
lines. Direct replies can still play. You can ask allies to defend or
attack a building from its inspect card. Mission objectives are evaluated
independently of these announcements.

The tutorial reads step completion from the world and saves progress
with the match so a reload resumes at the same step.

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

To trace the first ambush, find `"id": "arch"` in `convoy.route`. The
wagons stop at (37, 43), while the signal fire is at (44, 47). The Arch
raiders and the friendly road patrol both refer to
`"convoy_checkpoint": "arch"`. Their delays are four and fourteen
seconds respectively. If the commander discovers the raiders' camp early,
the director can start their timer before the column arrives.

[`MissionConvoy`](../game/mission/mission_convoy.cpp) checks whether all
raiders at that checkpoint have spawned before counting time at the fire.
To change how long the player must hold the signal, edit
`convoy.signal_seconds`. To change how many wagons must reach Beacon Post,
edit `min_count` on the `escort_convoy` condition and review the matching
defeat and optional conditions.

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
- The dead never appear out of thin air. A **dark portal** tears open where they
  arrive: before the entry points of a mission wave, round a shrine that wakes, and
  beside a stronghold that raises recruits. At most four companies share a gate and
  march out of it one after another, so a large wave opens several. A dragon gets a
  wider gate of its own. The gate closes behind the last company, and while it burns
  it lights up the ground around it for anyone who has explored the place.
- A zone can fill its ground with a thin haze, and announces when it wakes, when
  a wave rises and when it is cleared.
- A broken shrine also gives up one **weapon** for the commander, drawn from the
  `iron_sepulcher_shrine` loot table in `weapons.json` and reserved for the side
  that broke it. The draw follows the match seed, so it survives reloads and
  replays. See [the commander's weapons](COMBAT_SYSTEM.md#the-commanders-weapons).

Clearing a zone is a strategic choice: a hoard that finances the next push, at
the price of a fight you did not have to take. Missions can also field the dead
as an ordinary opponent with waves, as at the Sepulcher Bridge.

At the bridge the player defends a small Roman town with a forum and streets of
houses. The two ridges have level tops with room for several companies each, a
ramp at either end and a ballista already in place. Waves come out of portals before
the old tombs.

The first rising marches all the way. On the next three, roughly 20%, 35%
and 45% of the ordinary skeleton swordsmen can rush. The first runner onto
the bridge sounds a warning. The pack stops for 1.5 seconds, then runs at
1.7 times its usual pace for 7.5 seconds. The rest keep marching. Use the
pause to concentrate fire or brace the gate. Later endless risings keep the
same 45% share. A company raised from the dead cannot rush again.

At the gate, skeleton archers cover the approach and shoot exposed defenders.
Watch for a beam between a Grave Priest and fallen skeletons. Killing the priest
or drawing it out of range within two seconds stops the raising. A successful
cast brings the company back once at half health and starts a nine-second
cooldown for that priest.

On the north bank of the Grey Water, each `mausoleum` with a `radius` greater
than the default 3 metres marks a patch of permanent blight. The radius is
measured in world metres and affects only the ground and vegetation. The
patches overlap up to the water's edge. A `scouted_areas` entry lets the player
see the graveyard at the bridge from the start. Troops there stay hidden
until someone has sight of them. Leave `radius` off the tombs around a shrine
to let its ground heal when the player takes it.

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

Each side shrine has a thread to the Sepulcher on the minimap. Capturing
the shrine cuts the thread and wakes a distant roar. Between the two Barrow
Field risings, stand Fabius or a fighting squad within 3.5 metres of either
burial stone for one second. Each stone broken keeps one company of swordsmen
underground. The priest still rises.

Clearing Barrow Field creates a separate checkpoint. On defeat, resume from
the field or restart the mission. On the Iron Way, use Rally to plant the flag
and bring the surviving squads back together before waking the final shrine.
If the Roll-Caller is still abroad when the dragon rises, drive him off within
ten seconds or two weakened guardians will join the fight. Only Fabius can
kill him. His calls and rescue deadlines continue in army view.

The Waystation swordsman is Titus. His company’s survival determines who
answers the final roll. Every victory reveals the origin of the prison and
the fate of the first watch before the battle report.

A squad's `source_zone` links it to a shrine. Purifying the source prevents
that squad from rising in a future wave. Troops already in the field stay in
the fight. `player_setup.reinforcements` uses `on_capture` and
`on_zone_cleared` to add survivors. The `min_count` of `sepulcher_overrun`
counts simultaneously converted posts.

## The campaign: the Second Punic War

The [campaign file](../assets/campaigns/second_punic_war.json) lists the
battles in order. The goal column describes the main task in addition to
eliminating enemy commanders. Follow the [scenario notes](BARCID_SCENARIOS.md)
for the design of each battle and a way to run its scripted playthrough.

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
difficulty does that (see [AI difficulty](AI_ARCHITECTURE.md#difficulty)).
Every region named by a mission must exist on the war table, every mission has at
least three defeat conditions, and when what a mission is _for_ changes, its
`teaching_goal` and the last column of the table above change with it.
