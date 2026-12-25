# The Economy

Armies are made of men, and men come from homes. That one fact shapes the whole
economy of Standard of Iron: you do not buy soldiers out of thin air; you raise
households, feed them, and send their sons to the barracks. Wood, stone, iron
and gold pay for the buildings and the equipment, but it is food and homes that
decide how big your army can grow.

## From field to legion

```text
builders reap grain or slaughter sheep ──► food
        food ──► a home raises a civilian
                    civilian walks to a barracks ──► reserve of men
                                    reserve ──► the barracks recruits troops
```

- **Farms** grow grain over a cycle and stay ripe until reaped. A field passes
  through five visible stages, from tilled stubble to heavy golden wheat, and
  each nation dresses its plot differently: a Roman limestone boundary, tiled
  granary and ox cart; a Punic mud-brick boundary, flat-roofed storehouse,
  threshing floor and well.
- **Builders** bring food in two ways: reaping a ripe field, or slaughtering a
  sheep. A sheep is a moving target, so the job follows it, then holds it still.
  The game is light-hearted, so the slaughter is slapstick: a mallet, a dizzy
  sheep, orbiting stars.
- **Homes** spend food to raise civilians, six over a home's lifetime or nine
  with Housing. Each civilian walks to the nearest barracks with room and adds
  a household to its **reserve**. Rome gains 18 men and Carthage gains 12.
- **Barracks** spend reserve to recruit. A squad costs as many men as it fields,
  so a Roman legionary squad of eighteen costs eighteen men of reserve, plus
  resources.

Every resource a builder gathers is carried to a barracks yard and credited
there, so where you build your barracks relative to your woods and quarries
matters. One trip returns 80 wood from a tree, 35 stone, 45 iron, 60 grain or 35
food from a sheep. Work times live in `assets/data/construction/catalog.json`,
yields in `game/systems/harvest_yields.h`, and a crew below full strength works
more slowly.

## Philosophers and building upgrades

Recruit a **philosopher** at a temple and select them to open Research. Each
player has two places for philosophers across all temples, including orders
in training and in queues. Healers have a separate limit.

| Study   | Time       | Effect on current and future buildings                                                             |
| ------- | ---------- | -------------------------------------------------------------------------------------------------- |
| Housing | 30 seconds | Each home can raise nine civilians over its lifetime. A home that raised six can raise three more. |
| Masonry | 30 seconds | All other buildings gain 25% maximum health. Damaged buildings keep the same fraction of health.   |

Each philosopher can study one subject at a time. Two philosophers can study
different subjects together. If a philosopher falls, select another and choose
**Resume**. Completed upgrades last for the match.

Philosophers also command lightning. They only cast when you order an attack or
someone hits them; see [Battle](COMBAT_SYSTEM.md#the-roster-and-its-balance).

A Roman philosopher carries a scroll and wears a white robe with a crimson
sash. Look for a tall headwrap and a writing tablet in Carthage. When Housing
finishes, homes gain a second floor. Roman homes have tiled roofs and
Carthaginian homes have striped canopies. Masonry adds stone reinforcements
to other buildings.

## One unit: men

Every population number in the game is a count of **men**. A squad counts the
soldiers it fields at its current strength; a commander, healer, philosopher or civilian is
one man; a ballista needs three operators and every other siege engine four. The
interface uses two words for it and never says "population":

- **Reserve**: men a barracks or temple holds and spends when it recruits.
- **Manpower**: men in the field, shown against how many more you could raise
  under the map's cap.

The same count appears in the top bar, the AI's budget, the refusal message
("Not enough reserve: 7 / 18 men") and the battle report's recruits, kills and
losses. A recruit you cannot pay for in men is refused for reserve, never for
resources, so the message always names the real shortage.

The recruit price and the army-cap weight of a troop are different numbers on
purpose: one tunes how hard an army is to pay for, the other how large it may
grow.

## Working crews

Builders are squads too, and a few rules make them pleasant to manage:

- **Several crews, one site.** Every crew named by one build order works the same
  site, and the work advances by the hands actually on it.
- **Each crew takes its own tree.** Sending several crews to one resource sends
  the first to it and the rest to their own nodes nearby, instead of queueing.
- **Standing orders.** Felling, quarrying, reaping and slaughtering are
  _rounds_: a crew keeps returning to the nearest node of the same kind around
  where it was sent, and Auto Gather picks a resource for an idle crew. A crew
  that finishes a building goes back to the gathering it was doing before.
- **Queues and repeats.** Shift-placing buildings queues them on the selected
  crews in order. A barracks can repeat a recruit as long as men and resources
  allow.
- **Builders keep off slopes.** A crew's approach to its job never crosses a hill
  slope; it walks round by the ramp.
- **Walls pay for themselves early.** A wall link costs 6 wood, a gate 20 and a
  tower 35 wood and 35 stone, so a town can wall itself before it is attacked
  rather than twenty minutes in.

Builders work with their own animations (hammering, sawing, chiselling,
reaping with a sickle) rather than swinging a sword at a tree.

## Gold, markets and cursed veins

Every skirmish map runs short of stone or timber somewhere between minutes 10
and 25. What keeps a long match going is gold:

- **The marketplace** turns gold into whatever the town lacks, and sends or
  requests resources between allies (up to 500 at a time). Carthage's
  marketplace is an **emporion** that also earns gold from trade: 30 a minute,
  plus 5 for each farm nearby.
- **Cursed gold veins** are neutral crags of dark rock split by a seam of gold,
  captured like a village. The owner earns 25 gold every 30 seconds, and on the
  same beat the curse takes 10 health from each of their troops within 9 m. A
  vein pays well and slowly bleeds whoever stands guard on it, so you take it,
  then step back. The four numbers live at the top of
  `game/systems/cursed_gold_vein_system.h`; on the minimap a vein shows as
  neutral, yours, the enemy's or destroyed.

## Teaching the economy

The economy is the part of the game new players find hardest, so three surfaces
explain it. All of them read the same view model (`game.economy`, from
`app/viewmodels/economy_view_model.h`) and the same vocabulary in
`ui/qml/EconomyGuide.qml`, so the HUD and the help never disagree.

- **Resource counters.** The resource bar is built from the engine's own
  resource list, never a literal list in QML, so a new resource cannot vanish
  from the HUD. A resource is shown when you own some, can gather it, can spend
  it, or a mission asks for it, even at zero. Every tooltip answers five questions
  in order: where it comes from, what spends it, how it is stored, what your
  builders are doing with it, and whether you lack enough for something you could
  do now.
- **The economy guide** (`EconomyHelpPanel.qml`, opened from ⚒ beside the
  counters) lists every resource with its sources and uses, every building a
  builder can raise, and every troop your nation can recruit, with costs and
  prerequisites.
- **Skirmish coaching** (`EconomyCoach.qml`) shows four steps under the wave
  tracker: gather, build, recruit, keep an army. Completion is read from the
  state of the world, not tutorial flags, so an experienced player clears it just
  by playing.

The numbers in all three come from authoritative sources, assembled by
`app/economy/economy_overview.cpp`: construction costs and times from the
catalogue, troop costs from the troop profiles, yields from `harvest_yields.h`.
The view model is rebuilt on the render thread from snapshots and published only
when it changes.

## A town that looks lived in

A town is not only an economy screen, so houses, farms and markets carry
presentation-only life:

- **Homes** come in three forms per nation. Hearths vent smoke through the
  opening each model actually has. Shutters stand open by day and close at dusk,
  washing hangs out, and lamps come on one house at a time as the light fails.
  The rule is that nothing moves in lockstep: every house derives its timing from
  its own id, so a street of a hundred houses never animates together.
  Occasionally a resident spills their soup on the doorstep.
- **Farms** are worked by presentation-only field hands, drawn as the nation's
  own civilians, and now and then one of them stops for a nap.
- **Marketplaces** are open courts with billowing awnings, stall sellers,
  haggling buyers and porters. A city map can give one another `style`: a
  portico, a basilica, a quay, open stalls, a fountain, or a stable with three
  horses that a commander can ride.

All of this is skipped for buildings too small on screen to read, is cut back
under Reduced effects, and never touches the simulation.

## Where things live

| What                                | Where                                                                     |
| ----------------------------------- | ------------------------------------------------------------------------- |
| Costs and work times                | `assets/data/construction/catalog.json`                                   |
| Troop prices and squad sizes        | `assets/data/troops/base.json`, `assets/data/nations/*.json`              |
| Yields                              | `game/systems/harvest_yields.h`                                           |
| Farms, homes, civilians             | `game/systems/economy/`, `game/systems/recruitment_rules.h`               |
| Nation economy (levy, grant, trade) | the `economy` block of each nation file                                   |
| The economy view                    | `app/economy/economy_overview.cpp`, `app/viewmodels/economy_view_model.h` |
| Player-facing help                  | `ui/qml/EconomyGuide.qml`, `EconomyHelpPanel.qml`, `EconomyCoach.qml`     |
