# Battle

This document covers how fighting works in Standard of Iron: how a blow is
decided, what each kind of troop is for, how Rome and Carthage fight
differently, what it is like to take the field as the commander, and how a
battle is won or lost.

## How a fight is resolved

All fighting is run by `Game::Systems::CombatSystem`, once per simulation tick,
in a fixed order:

1. Build one shared **query context**: who is where, who belongs to whom. Every
   later step reuses it instead of searching the world again.
2. **Commitment**: keep troops on the targets they already chose, so they do not
   flicker between equally close enemies.
3. **Ordinary attacks**: cooldowns, range checks, swings and shots, damage.
4. **Combat state and formation contact**: who is engaged, locked, or breaking
   off, and where two fronts meet.
5. **Specials**: siege engines, elephants, mounted charges.
6. **Automatic engagement**: idle troops pick up nearby enemies.
7. **Hit feedback and alerts**: staggers, blocks, the "under attack" warnings.

The order matters. Explicit orders are served before opportunistic ones, and
specials run on top of ordinary attacks, so an elephant's trample never replaces
the rules every other troop obeys.

### Who may attack whom

One rule decides whether a target is legal (`combat_system/target_rules.h`), and
when it says no it says why (`TargetRefusal`), so the cursor can explain a
refusal. Hostility comes from the owner registry, never from comparing owner ids:
allies, neutral camps, mission factions and wildlife all resolve through
`Combat::owners_are_hostile()`.

The rule also knows _why_ a target is being chosen. An **ordered** target (you,
the AI or a script picked it) may be a passive sheep or a neutral building. An
**auto-acquired** one may not: idle troops do not slaughter the local wildlife
or wander off after a neutral camp. Troops that cannot attack at all (healers,
builders) are filtered out when the order is given, so they never quietly become
fighters.

### Reach, walls and woods

A unit's attack range is its outer reach; ranged troops may also have a minimum
range, inside which they cannot shoot. Melee reach takes formation geometry into
account: two blocks of men meet at their fronts, not their centres.

A wall or a shut gate between two swordsmen means they cannot fight, however
close they are (`Combat::structure_separates_combatants()`). An ordered attack
on a target behind a wall finds a way round, and pathfinding proves the route
exists. Automatic engagement is more careful: an idle troop will not set off on a
long detour round a fortification just because it can see an enemy through the
gate. Arrows do not obey the melee wall rule; a wall that stops two swordsmen
does not stop a volley.

**Woods** hide the men inside and turn arrows. A unit standing among trees takes
60% of normal missile damage. It is also concealed: an enemy can see it only from
inside the same wood, within 5.5 m, even while it shoots or fights. Only light
troops may enter a wood at all (see
[PATHFINDING_ARCHITECTURE.md](PATHFINDING_ARCHITECTURE.md)), so an ambush is a
job for skirmishers.

### Melee

When two bodies meet, a **melee lock** holds them: they are fighting now, not
walking, and move orders are refused until the fight lets them go. A locked troop
that is pushed gives ground slowly, still fighting.

Each swing between soldiers who can defend resolves as **clean**, **heavy**,
**blocked** (reduced damage) or **evaded** (none). The outcome is not random. A
deterministic sequence, phased by the two fighters' identities, produces a
varied-looking exchange that replays exactly and keeps the long-run damage rate
what the numbers say. Damage lands when the animated blade reaches its target
(the strike marker in the clip), not when the swing starts.

Damage passes through independent modifiers that multiply together:

- **counters**: what kind of troop is hitting what kind (below);
- **high ground**: archers and spearmen shooting or striking down a slope;
- **stance**: Hold trades movement for range, damage and endurance;
- **Defence Mode**: a testudo or shield wall protects in the directions it faces;
- **army cohesion**: a formed army takes less damage than a disrupted one;
- **forest cover** against missiles.

### Specials

- **Siege engines** batter structures from range and take triple damage from
  infantry in melee. Catapults, rams and siege towers need four builders on site
  to construct, ballistas three, and the crew leave their squads to man the
  finished engine. Siege towers and ladders put troops onto enemy walls.
- **Elephants** trample into a formation rather than stopping at its edge, and a
  routed elephant can panic. Archers are their maintained counter. An elephant
  charging a Roman triplex acies looks for an open lane and runs it (see
  [FORMATION_ARCHITECTURE.md](FORMATION_ARCHITECTURE.md)).
- **Cavalry charges** build speed into impact. A troop standing in a defensive
  layout cannot start one.

### Choosing and keeping targets

Whether a troop walks after its target is decided in one file,
`combat_system/target_assignment.cpp`. Every automatic writer of a target names
its reason, and the reason decides whether to chase. A unit that is hit answers
its attacker unless it is already fighting someone else, and it chases only as
far as its standing order allows. A guard returns to its post, and Hold means
hold. Chase destinations sit on a ring around the target at the attacker's own
angle, so twenty men chasing one enemy spread out instead of stacking on one
point.

## The roster and its balance

Balance is not "every unit is worth its price in a vacuum". Each troop has a job,
and its strengths and weaknesses are deliberate:

| Troop                 | For                                                                      | Against                                      |
| --------------------- | ------------------------------------------------------------------------ | -------------------------------------------- |
| **Swordsmen**         | heavy line infantry; win an ordinary infantry fight, beat spears head-on | cavalry on the flank, archers on high ground |
| **Spearmen**          | stop cavalry: 2.5× damage against horse; strong on high ground           | swordsmen in a straight line fight           |
| **Archers, slingers** | ranged pressure, 1.8× from high ground, 1.68× against elephants          | anything that reaches them                   |
| **Cavalry**           | speed: choose the approach, hit flanks, run down archers, break off      | spears                                       |
| **Siege**             | positional pressure on walls and troops from range                       | infantry in melee: 3× damage                 |
| **Elephants**         | shock: trample through a formation                                       | archers, open lanes                          |
| **Commanders**        | an aura and signature moves that lift an army                            | a whole line on their own                    |
| **Healers**           | keep a line standing: heal nearby friendly troops every 1.5 s            | anything in melee: 4× weapon damage          |

The numbers live in data and code, never in this document: troop stats in
`assets/data/troops/base.json`, nation variants in `assets/data/nations/`,
multipliers in `game/systems/combat_system/combat_types.h`. What holds them to
their roles is **`balance_sim`**, which runs deterministic matchups through the
real simulation: spears against cavalry, cavalry against archers, archers
against elephants, infantry against siege, a commander against four lines of
legionaries, and the Roman and Carthaginian lines against each other. Each
fixture in `assets/balance/` states what should happen and within what bounds,
and the tool fails when a change breaks a relationship. A new rule like "X
counters Y" is only real once there is a fixture for it.

**Healers, builders and civilians** never go looking for a fight. They strike
back when an enemy reaches them. Of the three only civilians accept an attack
order. When they are following a commander or escorting someone into a battle,
they stop short of the enemy and wait behind.

**Healers** tend the wounded of their own side and their allies without being
told, about 15 HP a pulse within a few metres. A troop can be healed only once
every 1.5 seconds however many healers stand near it, so stacking healers buys
reach, not speed. Healers heal each other badly (a quarter of a pulse, then an
eighth, then nothing until eight seconds pass), so a knot of healers cannot keep
itself alive forever. Each player, the AI included, may have only two healers at
once, counting those in training and in the queue; a healer's death, or a
cancelled order, frees the slot.

When a fixture fails, check the layers before touching damage: did the right
troops load, did they form up as intended, did they actually make contact, did a
target or range rule get in the way, and only then the numbers.

The recruit price of a troop and the space it takes in the army cap are
different numbers on purpose: one tunes how hard an army is to pay for, the
other how big it may get. Every troop also carries lore (role, strengths,
weaknesses, history), shown in the unit details panel, and a balance change that
makes that text wrong is a bug too.

## Rome and Carthage

The two nations share a roster of troop kinds but not a way of making war.

**Rome turns men into an army.** Citizens are Rome's resource: a Roman
civilian brings 18 men to the reserve where a Carthaginian brings 12, and every
two minutes a _levy_ adds five men for each home near a barracks, so Rome always
has the next army coming. The
legion is velites, hastati, principes and triarii, with a few equites. Its own
buildings are the **castra**, a forward marching camp that heals troops nearby,
and the **fabrica**, an armoury that makes iron-hungry heavy infantry cheaper
and is required for triarii. Rome is slow, poor in cavalry and short of iron, and
it wins by attrition: lose a battle, come back with the next levy, win the war.

**Carthage turns gold into an army.** Its own citizens are few, and its strength
is hired. The **mercenary camp** recruits whole bands for gold alone: a Gallic
warband, Iberian scutarii, Balearic slingers, Numidian horse, Iberian and Gallic
cavalry. Bands must be paid every minute; unpaid, they lose morale and fight
worse (they do not desert). Its marketplace is an **emporion** that earns gold
from trade and the farms around it. Elephants come only from the **elephant
stables**. Carthage is fast, varied and decisive, and it wins by annihilation:
one perfect battle, an envelopment. It loses by running out of money.

Each nation has three historical commanders, each with an aura and signature
moves. Everything is data in the nation
files (`levy`, `unique_buildings`, `mercenary_bands`, `fabrica_discount`), and
one price rule, `quote_recruit`, serves the player, the AI and the HUD alike.

The history is the frame, and the dark fantasy sits on top: Rome is pious and
superstitious, and it is not entirely wrong to be. The dead of the Iron Sepulcher
rise in the campaign, and the game is allowed to be funny about all of it.

## The commander in person

At any moment you can drop from the army view into your commander and fight on
foot, in third person, with weight and timing that owe a lot to the Souls games.
The camera dives from where you were looking onto the commander's shoulder
rather than cutting, and when the battle ends while you are on the ground, the
camera holds on the final blow for a few seconds before the verdict.

**Movement.** Only what you can see stops you, and only if it is too high to
step on. You slip between trees a formation would route round, walk over a low
stone, jump a higher one, go round a boulder you walk straight into and slide
along a wall. You can pass between a ruin's columns and step onto a shrine's
plinth. Unlike the army, you can scramble up a hillside instead of using the
ramps, walk the low skirts of mountains, and go down any slope on foot or in a
jump. Water lets you in to the shins.
[PATHFINDING_ARCHITECTURE.md](PATHFINDING_ARCHITECTURE.md) has the rules.

**The view.** The camera hangs on one spring that follows the height of his
feet, so steps, jumps and falls reach it smoothed. It stands back and widens
while you hold the run key, not while he is actually running, so losing his
breath changes his pace and not the picture. Nothing made for commanding from
above is drawn down here: no order flags, aura zones, selection or range rings.
New markers of that kind ask `command_marks_visible()` first. A hit shows as a
bare number and sparks where the weapon met the body.

A dodge is a 2.5 m leap with invulnerability for its first 0.2 seconds,
in whichever direction you roll. The model flips forward, sideways or backward
to match.

**Fighting.** One press is one attack. Holding the button chains the next one at
the end of the recovery window, and the blade comes back from where the last
swing left it. A strike lunges up to 1.2 m to close on its target, and its
direction is yours to aim during the wind-up but committed once it is thrown.
A thrust stops where its point reaches the man. A cut that still has travel
left when it reaches him spends it stepping round him.
Guarding blocks blows inside its arc. A _perfect_ guard, raised just as the blow
lands, opens the attacker up. Lock-on reaches 20 m within 70° of the view and
lets go beyond 26 m.

**Where a blow lands.** A weapon is traced through the air, and how it was swung
and where it met the body decide what happens next. An overhead chop comes down
on the head. A slash crosses the body, and takes an arm when it lands off the
centre line. A thrust or an arrow lands at the height its point arrived at, so a
low spear takes the legs. A blow to the head costs a third more, one to an arm
or a leg a little less, and nothing is rolled: the same blow in the same place
always costs the same. Soldiers who carry shields (swordsmen
and spearmen) turn an ordinary blow that comes at them from the front, letting
two fifths of it through, with the knock of iron on wood and a shower of sparks
to tell you so. A turned blow lands with half the weight in your hand and gives
no stamina back. Three things get past a shield: a heavy blow, a blow from the
flank or rear, and a blow that catches the man in the middle of his own swing.

**What you see is what hits.** A blow lands only where the weapon on screen
went. The trace reads the same animation clip the body is drawn with, on the
same clock, at the size the body is drawn, with a weapon as long as the one in
its hand. A spear point that passes beside a man misses him, and a sword that
stops short of him cuts air. This holds for every blow you can see from the
ground, yours and the ones thrown at you. Nothing keeps a separate idea of how
far a weapon reaches: where duellists stand, how far a strike lunges and how
long an arc is painted for a swing are all measured from how far the drawn clip
carries the drawn weapon. A commander's sword reaches a little under a metre and
his spear about 1.4 m, so duellists stand closer than they used to and a spear
keeps a swordsman at the end of it. A lone enemy who has started a blow at you
stands where he threw it until it is over, so stepping out of its reach makes
it miss, and the swing has his whole body whatever his feet were doing. A blow
that has begun is thrown: nobody's next attack starts before the weapon of the
one before it has passed, so a telegraphed overhead always comes down. A weapon's reach in the equipment panel is
how much longer than the standard issue it is drawn. The Arena gate measures the
gap between the hand a blow is traced from and the hand on screen in every
frame of every `rpg_*` scenario, and fails a scenario where they part by more
than 20 cm.

**Being hit.** Every blow that reaches you ends one of five ways (hurt, blocked,
parried, dodged, guard broken) and is recorded once, with the side it came from
and the part of you it struck. The camera, the sounds and the screen all read
that one record. The edge of the screen lights on the side the blow came from,
red when it hurt and bronze when your guard took it, so a hit from behind your
shield explains itself. Damage with nobody behind it, such as fire, lights every
edge. A blow that catches you mid-swing costs you poise, not the swing: you can
trade through two ordinary blows, and only the third breaks your attack. Men
pressing you take their swings three quarters of a second apart, never together,
so each can be guarded, dodged or answered. A lone enemy waiting his turn keeps
a few paces off, on the side you are facing, and comes in only when he is let
through.

**Wounds.** The small figure beside the health bar is your body. Each part
reddens as blows land there, and once a part has cost you about a sixth of your
health it is wounded: wounded legs slow your stride, wounded arms weaken your
blows, a wounded torso slows the return of stamina and a wounded head slows the
recovery of posture. Wounds are shares of whatever health is missing, so healing
closes them, and the commander's own figure grows bloodier as his health falls.
Enemy commanders carry wounds by the same rules.

**Stamina.** A light attack costs 12, a heavy 22, a dodge 18, and guarding 8 a
second, out of at least 180. Regeneration is at least 30 a second after a short
pause, so a breath of six seconds refills the bar. Run it dry and he is winded: he
walks, whatever you hold, until 35% of it is back. These were tuned in play:
with the old generic costs, a commander got six swings and then stood winded for
most of every fight.

**Crowds and duels.** When a squad fights a single body (you, or an enemy hero)
its soldiers form rings round you rather than standing in their marching grid.
Only the first ring presses in, the rest wait in the ready stance, and the men
pressing are rotated so the same few are not on you forever. An AI commander who
sees you coming alone, with nobody else near and at least half his health, will
accept the duel instead of turning his back.

**What stays the same.** Direct control replaces the commander's route follower
with your input and nothing else. Collision, damage, guard and the rest are the
simulation's rules. Input is recorded as intent and applied on the tick, so a
direct-control fight replays exactly. Settings let you change sensitivity,
inversion, field of view and the camera distance, and make guard a toggle.

The mode is held to a gate: `tools/arena/rpg_gate_manifest.json` lists the
`rpg_*` Arena scenarios (lock-on, buffering, stamina refusal and recovery,
obstacle sliding, crowd pressure), each run through the real renderer with a
per-frame trace of the commander's pose and camera.

## The commander's weapons

Every commander carries real weapons, and a better one is worth fighting for.
The catalogue, `assets/data/commanders/weapons.json`, holds seven or eight
swords, spears and bows apiece, loosely drawn from the period: the gladius and
the falcata, the hasta and the sarissa, the Cretan and Scythian bows, and a few
pieces of the Iron Sepulcher's grave iron. Each is _ordinary_, _improved_ or
_rare_, and none is simply better. The falcata hits harder and recovers slower,
the Numidian javelin is quick and shallow, the sarissa out-reaches everything
and turns like a cart.

On top of any weapon can sit one of three enchantments. **Fire** sets the
struck alight for a few seconds. **Frost** slows them. **Venom** keeps taking
health after the blow. Each costs something (fire tires the arm, frost slows
the swing, venom blunts the edge), and each changes the weapon's look: the
steel takes the colour, and the burning, chilled or poisoned target shows it.

**The numbers are relative.** A commander's own signature weapon is the
yardstick and changes nothing, so the roster's balance is untouched until a
weapon changes hands. Another weapon multiplies damage, swing or draw time,
stamina per attack, guard break and finishing blows, and adds reach or range.
The simulation applies the same numbers the equipment panel prints.

**Anyone can carry anything.** Every commander can fight with a sword, a spear
or a bow, and the attacks, reach and range follow the weapon in hand. What the
body changes is mastery: a commander's own kind of weapon (and a bow
commander's sidearm) gets the full damage, while a weapon of another family goes
without the 20% mastery bonus and so hits about a sixth softer. A sword or spear
commander who takes up a bow can shoot, swapping to it with the weapon toggle.
A borrowed weapon is held in the commander's usual stance.

**Where weapons come from.** A fallen commander drops exactly the weapons he
held. A broken Iron Sepulcher shrine gives one weapon from a loot table: a
quarter rare and half enchanted by default, with the draw fixed by the match
seed and the zone, so a reload or a replay gives the same weapon and a shrine
never pays twice. Drops stand upright above the ground, turning slowly under
their own light in the colour of their tier or their magic, so they can be
found at night.

**Taking them.** The commander you are riding takes a weapon only when you
press **G** within about two metres of it. Standing on a weapon does not take
it. A taken weapon goes into the pack, which holds twelve, with a flash and a
sound. A full pack refuses with a message, and a shrine's weapon stays reserved
for the side that broke it. AI commanders, and yours while you command the
army, walk over weapons to take them; the AI waits eight seconds first, so a
player racing for a drop gets there first. The AI picks up a better weapon of a
kind it is trained in and wields it.

**Throwing them out.** Anything in the pack can be dropped from the equipment
panel with its ✕, a right-click, **Del** or the Drop button. It falls at the
commander's feet and is not picked up again until they walk away and come back.
A dropped campaign weapon leaves the armoury when the mission is won.

**Keeping them.** Packs and hands are saved with the match and checkpointed in
replays. In a campaign, weapons won in a mission are banked in the campaign's
armoury when the mission is won, and the next mission starts with them, unless
its file sets `"campaign_armoury": false` because it issues its own kit.
Winning a mission twice banks nothing twice. A skirmish never sees the
campaign's weapons: every commander starts with the one he is known for.

## Winning and losing

Victory rules look simple to a player (destroy the enemy, survive until dawn,
take the shrine, keep the general alive), and the system keeps them that simple
to author. Maps and missions both describe their conditions in content, and one
translation layer turns either into the same typed `VictoryRuleSet`. Any
satisfied victory rule wins and any satisfied defeat rule loses.

Unless content says otherwise, you lose when your commander dies, or when your
army has been reduced to the commander alone. That second rule is armed only once
you have actually had an army, so a mission that starts you with a lone
commander does not end on the first tick. Because that death can end a mission,
the game warns you when your commander is attacked in the army view, badly
wounded or about to fall. Once the verdict is in, the battlefield is held as the
battle report describes it.

Rules are cheap to evaluate. The service rebuilds one summary of the world only
when something relevant happens (a unit spawns or dies, a barracks changes
hands) and checks every rule against it. Objective timers advance on simulation
ticks, never on wall-clock time, and the whole victory state (elapsed time,
which rules are armed, progress) is saved with the match. Adding a new kind of
objective means a typed rule, a place in the translation layer, the events that
should wake it, and a test.

Mission objectives, waves and the campaign are described in
[WORLD_AND_MISSIONS.md](WORLD_AND_MISSIONS.md).
