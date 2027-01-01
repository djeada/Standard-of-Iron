# Combat

A cavalry charge hits a line of spearmen. The horses stop while the centres
of the two units are still several metres apart, and the riders take the
damage. Two pieces of code explain why. The simulation tests contact against
the first occupied rank of spears. Then the hit resolver checks whether the
spearmen are holding their ground.

You can reproduce the encounter with [the balance simulator](#the-roster-and-its-balance).
For a duel at ground level, start with [the commander in person](#the-commander-in-person).

## How a fight is resolved

The [system registry](../game/systems/runtime_system_registry.cpp) sets the
order of a tick. The input phase handles commands and advances projectiles
already in flight. Movement updates positions and forest cover. In the combat
phase, the engagement systems allocate places around targets before
[CombatSystem::update](../game/systems/combat_system.cpp) runs.

1. Rebuild the shared combat query context and update target commitments.
2. Process hit feedback and advance combat state, including spear braces,
   mounted charge attempts and attacks already in progress.
3. [Process attacks](../game/systems/combat_system/attack_processor.cpp).
   Each eligible attacker updates its cooldown, selects a target and checks
   reach. A mounted unit mid-charge skips its ordinary strike.
4. Update contact between formations, then run siege and elephant abilities.
5. Look for nearby enemies to engage, update threat alerts and refresh target
   commitments without advancing time a second time.

The commander, loot and healing systems run afterwards. This ordering explains
why a commander can drop a weapon on the tick of death, while an arrow fired
during combat travels on a later tick.

### A charge against held spears

[The charge processor](../game/systems/combat_system/mounted_charge_processor.cpp)
checks speed, contact and whether the cavalry's current layout permits a
charge. [The contact test](../game/systems/combat_actions/body_impact.cpp)
takes gaps from casualties into account. If the front soldier in a file has
fallen, the next occupied rank can still stop the horse.

For an ordinary cavalry impact on infantry,
[`resolve_mounted_charge_impact_hit`](../game/systems/combat_system/combat_hit_resolver.cpp)
calculates raw damage from a quarter of the infantry's remaining health.
Against held spears it uses half the cavalry's remaining health instead,
rounds up and applies the hit to the riders. A charging unit with 101 HP
therefore takes a raw hit of 51. The resolver interrupts the charge so it
cannot hit another file on the same pass.

Survivors can close for ordinary melee. The spearmen's 2.5× damage against
cavalry applies to those attacks separately. To charge the same spear line
again the riders must first break contact and build up speed.

### Who may attack whom

The [command validator](../game/command/command_validator.cpp) checks the
target, then removes units that cannot carry out the order. A mixed selection
can still attack after the validator removes builders and healers. If nobody
is left, it returns `NoSubjects`.

[Target rules](../game/systems/combat_system/target_rules.cpp) check
ownership, alliances, health, concealment and whether the target is a permitted
kind of entity. Rams and siege towers can attack only structures. A
`TargetRefusal` distinguishes a missing target from an ally, a warded
structure or an enemy hidden in trees.

Intent matters too. Player orders use `Ordered`. AI attack commands use
`AutoAcquired`. For example, a player can order an attack on a sheep.
Automatic targeting always leaves sheep alone and ignores other passive
wildlife outside striking distance.

[Target assignment](../game/systems/combat_system/target_assignment.cpp)
records why a unit picked a target. A patrol can strike a passing enemy
without pursuing it. A guard may give chase within its assigned area and
then return to its post. Hold, testudo and shield wall keep the formation
in place when an enemy moves out of reach.

### Reach, walls and woods

Two blocks of infantry can fight as soon as their fronts meet. In melee,
a wall or closed gate can still separate them. Ranged weapons have an outer
reach and may also have a minimum range. A volley can cross a wall.

To post archers on a friendly wall, select the company and right-click the
stretch you want it to defend. The company finds a stair or ladder and
lines up around the spot you chose. You can give another company its order
while the first is still approaching. Each reserves space on the boards.
If the walk is full, the extra companies wait below.

Suppose you order swordsmen and archers to attack a unit inside a fort.
[`apply_attack()`](../game/command/command_unit_orders.cpp) splits the
selection by access. The archers keep the original target. For each melee
unit the game asks whether it can walk to a striking position. If the way
is blocked, `storm()` looks for an intervening gate. When it finds one, the
swordsmen attack the gate and queue an attack-move to the original position.
If the enemy runs away during the siege, that queued destination stays put.
See [pathfinding](PATHFINDING_ARCHITECTURE.md) for how reachability works.

[Forest cover](../game/systems/forest_cover_system.cpp) affects both sight
and damage. To spot a concealed enemy, a scout must enter the same patch of
forest and get within 5.5 m. Firing from cover preserves concealment. Even
after the target is visible, the forest reduces ordinary ranged damage to
60% of its usual value.

### Surviving an Iron Dragon

Keep archers near the bridge. The dragon cruises above melee reach and dives
to breathe fire. The inner ring closes as it inhales. Move troops outside the
outer ring before the shot lands. The dragon commits to that spot, so running
can leave it scorching empty ground. Wait four seconds before crossing the
burning patch.

With no troops in reach, a dragon without orders can attack an exposed enemy
building. Even a hit on the edge of a large building can light it. Each
damaging breath refreshes the same seven-second fire. Archers can hit the
dragon throughout its dive and climb.

### Melee and damage

A melee lock keeps opponents in contact through a swing. Locked troops can
give ground while fighting. For ordinary timed melee attacks, the attack
processor starts the action and the strike lands later in the animation.

The [melee exchange](../game/systems/combat_system/melee_exchange.cpp) uses
an eight-swing sequence when the defender can respond. The two entity IDs
determine the starting point. Four clean hits, two blocks, one evasion and
one heavy hit give a varied rhythm that a replay can reproduce. The code
checks the totals at compile time. The damage factors add up to
`4 × 1.375 + 2 × 0.4 + 0 + 1.7 = 8`, so a whole cycle preserves the average
damage before rounding. The timing weights preserve the average cooldown.

[Attack modifiers](../game/systems/combat_system/attack_stat_modifiers.cpp)
combine troop matchups, elevation, Hold, rank, mercenary pay and terrain.
For example, archers and spearmen gain 1.8× damage when more than 0.5 m
above the target on open ground. From a wall walk the factor is 1.35×.
Archers shooting at enemies on a wall from below face a further 0.65× cover
factor. Passengers on a floating raft take 1.35× damage.

[Damage application](../game/systems/combat_system/damage_application.cpp)
accounts for army cohesion and [defensive layouts](FORMATION_ARCHITECTURE.md#defence-mode),
updates health and records casualties. Carthage's shield wall protects its
front. Rome's testudo also catches arrows from other directions. Both cost
movement speed and attack power.

### Veteran troops

An eligible company earns one XP per point of health an enemy combatant
actually loses to an unblocked hit. A 40-damage strike on an enemy with
15 HP left earns at most 15 XP. Hits on allies, buildings, wildlife, civilians,
healers and philosophers give none. Commanders have their own
[progression](#merchants-and-training).

At [5,000 XP](../game/core/component_core.h) the squad becomes a veteran.
Maximum health rises by 15% and regular attacks deal 10% more damage.
Current health scales proportionally, so a half-wounded squad stays half
wounded. Splitting a squad preserves rank and experience in both halves.
Roman swordsmen can also earn the first rank by surviving 20 battles and
the second by surviving 40. The first rank applies once whichever way
they earn it.

Look for a gold double chevron at promotion, then red crests on Roman
infantry or turquoise plumes on Carthaginian infantry. Selection shows the
squad's experience or rank.

## The roster and its balance

[The spear and cavalry fixture](../assets/balance/02_spear_vs_cavalry.json)
starts four Roman spearman units on Hold opposite two Roman mounted swordsman
units ordered to charge. The armies begin 26 m apart. The fixture runs eight
seeds with a 120-second limit per battle. The spears must win at least 60%
of the time and at most 25% of battles can time out.

From the repository root with a configured build directory, run the
[balance simulator](../tools/balance_sim/README.md) for that matchup.

```sh
cmake --build build --target balance_sim
./build/bin/balance_sim --filter spear_vs_cavalry_frontal
```

If the result changes, first check which troops spawned and whether they
made contact in the intended stance. A timeout can mean the armies never
met. A charge that landed before the spears formed up is a different fight
from one that hit a settled line.

| Troop                     | Role                                                      | What to watch                          |
| ------------------------- | --------------------------------------------------------- | -------------------------------------- |
| Swordsmen                 | Hold the line and press spearmen                          | Cavalry on the flank and archers above |
| Spearmen                  | Stop a charge and deal 2.5× damage to cavalry             | Swordsmen in close quarters            |
| Archers and horse archers | Shoot from high ground and deal 1.68× damage to elephants | Enemies inside minimum range           |
| Slingers                  | Harass from a distance                                    | Fast enemies closing the gap           |
| Cavalry                   | Flank infantry and run down archers                       | Held spears                            |
| Siege engines             | Break fortifications                                      | Infantry deal 3× damage in melee       |
| Elephants                 | Trample through formations                                | Archers and open lanes                 |
| Commanders                | Support nearby troops with an aura and signature attacks  | Concentrated attacks from a full line  |
| Healers                   | Restore health to nearby allies                           | Exposed positions in melee             |

Start with [base troop profiles](../assets/data/troops/base.json) for damage,
cooldowns and range. [Combat constants](../game/systems/combat_system/combat_types.h)
define the tactical multipliers. Recruitment cost and army capacity are
separate values, so equal numbers of troops can represent different
investments. Keep the unit details panel's description of strengths and
weaknesses in sync with any balance change.

Catapults, rams and siege towers require four builders on site, ballistas
three. The builders leave their squads to crew the finished engine. Siege
towers and ladders let troops reach the wall walk. An elephant can trample
deep into a formation, panic when routed or follow an open lane through
[Roman ranks](FORMATION_ARCHITECTURE.md).

Healers, builders, civilians and philosophers can respond to attacks but
leave nearby enemies alone otherwise. Of the four, civilians and philosophers
accept explicit attack orders. A philosopher's thunderbolt reaches 8 m,
strikes every three seconds and slows enemies within 2 m to half speed for
2.5 seconds. Philosophers cannot fight hand to hand.

[Healing](../game/systems/healing_rules.cpp) has a cooldown on the recipient.
A unit can take one pulse every 1.5 seconds, however many healers surround
it. A squad's surviving soldiers limit how much health it can recover.
Healers receiving treatment get a quarter pulse, then an eighth, then need
eight seconds to recover. Each side can have two healers, including those
in training or queued. Death or cancellation frees a slot.

## Rome and Carthage

[Rome](../assets/data/nations/roman_republic.json) can replace infantry
quickly. Each civilian brings 18 recruits to the barracks. Every two minutes
the levy adds five more per home within 40 m. The castra heals nearby troops.
The fabrica reduces the iron cost of heavy infantry and unlocks triarii.
A Roman line can afford to fight several battles in succession if the
farms keep the households fed.

[Carthage](../assets/data/nations/carthage.json) gets 12 recruits per
civilian. With enough gold the mercenary camp can hire a Gallic warband,
Iberian scutarii, Balearic slingers, Numidian horse or Iberian and Gallic
cavalry. Each band draws pay every minute. Unpaid bands stay in the army
but deal 20% less damage. The emporion earns gold from trade and nearby
farms. Elephants require elephant stables.

[`quote_recruit`](../game/systems/economy/nation_recruitment.cpp) calculates
the price, recruiting building and manpower requirement. See
[the economy](ECONOMY.md) for how both nations supply the next wave.

## The commander in person

In single-player, press Enter to take control of your commander. Your army
keeps following its orders. You can still call nearby troops to form up
with Z, charge with N, hold with H or advance with B. Press Enter again to
return to the army view.

The controls here use the [default bindings](../ui/input_catalog.cpp).
The prompts in battle reflect your own bindings. Settings also let you
change sensitivity, inversion, field of view, camera distance and whether
guard is a toggle.

### Closing the distance

Use WASD to move and Shift to run. The camera follows your footing and
widens as you run. Press C to switch between close and chase views. T locks
onto a visible enemy within 20 m and 70° of the view. Q and E cycle left
and right. The lock drops beyond 26 m, on death or after a short loss of
sight. When the diamond turns gold, that individual soldier is in reach.

Left-click for a light attack, middle-click for a heavy attack or press F
for your weapon special. Hold the left button to request another swing
after recovery. You can steer through the wind-up. Once the strike begins,
the blade follows its committed path. A thrust stops on contact. A cut
with travel left can step around the target.

### Landing a chain

With a sword, land two light attacks and then press the middle button. A
clean hit earns the next move. Watch the pips and prompts after each swing.
The [combo planner](../game/systems/combat_actions/commander_combo.cpp)
leaves the 0.60-second window untouched while the action is running. A
slow weapon gives you the same time to respond after recovery as a quick one.

| Weapon and aim      | Default inputs                        | Result                                        |
| ------------------- | ------------------------------------- | --------------------------------------------- |
| Sword, quick finish | Left → Left → Middle                  | Two cuts lead into a finisher                 |
| Sword, crowd        | Left → Left → Left → Left             | The third swing spins through nearby enemies  |
| Sword, launch       | Left → Middle → Space → Middle        | Launch the target, strike in the air and dive |
| Spear, crowd        | Left → Middle → Left                  | Sweep after a thrust and finish on the ground |
| Spear, launch       | Left → Left → Middle → Space → Middle | Step into the second thrust before launching  |

These [sequences](../tests/systems/commander_combo_test.cpp) assume a
standard opener within reach. A directional opener or a move to close a
gap can change the next attack. A light hit can lead into a sweep with F.
A sweep or dive needs a clean first contact to hit nearby enemies. A swing
can hit each soldier once. Allies and enemies behind solid cover stay safe.

Consecutive blows scale damage by 1.0, 1.1, 1.2 and 1.5, capped at the
fourth step. First contact refunds 25% of the attack cost on a clean hit,
or 45% on a linked heavy or aerial attack. Hitting a crowd gives one refund.
A miss, dodge or shield deflection earns no follow-up. Guarding, changing
weapons, rolling, a hard interruption or giving back control ends the chain.

AI commanders can use the same chains. Watch the trails grow stronger
as hits accumulate. Bow commanders take longer draws against stationary
targets, shoot quickly at moving targets and retreat when pressed.

### Shooting a bow

Hold the primary attack button to draw. The ring around the reticle fills
as the bow comes up. Release to shoot immediately. A quick shot trades
power and accuracy for speed. For a steady shot, wait for the release
prompt. Press guard before releasing to cancel the draw.

You have two seconds at full draw before fatigue starts to widen your
aim. The ring then counts down to six seconds, when the commander lowers
the bow. Let go and press again to draw a fresh arrow.

### Where a blow lands

A spear point can pass beside a soldier even when the two fighters are
close enough to attack. [Weapon sampling](../game/systems/combat_actions/weapon_trace_sampling.cpp)
reads the hand and weapon positions in the animation clip. When a baked
clip is unavailable, the sampler can use the pose it was built from.
[The trace](../game/systems/combat_actions/weapon_trace.cpp) tests the
weapon's sweep against nearby bodies. Long spans are subdivided so a fast
blade can catch a target between samples.

This also determines how far apart duellists stand. A typical sword reaches
just under a metre and a spear about 1.4 m. The equipment panel reports the
change in length from standard issue. Stepping clear of a committed swing
can make it miss.

An overhead chop strikes the head. A slash can catch an arm off the centre
line. Thrusts and arrows land at the height of the point, so a low spear
can hit the legs. A head hit costs about a third more health and limb hits
cost a little less. A swordsman or spearman can deflect an ordinary frontal
blow with a shield. Only 40% of the damage gets through and the attacker
gets no stamina back. Heavy blows, attacks from the side or rear, and hits
during the defender's own swing can get past a shield.

### Guard, dodge and stamina

Right-click to guard. The [defence timing](../game/systems/combat_actions/commander_defense_timeline.h)
allows one 0.16-second perfect guard window each time you raise the shield.
A successful parry gives you one second to counter that attacker. Press F
while guarding to step into a shield bash. Dodge an unblockable attack with
V and a direction.

A standing dodge covers 2.5 m and costs 18 stamina. A running dodge covers
3.9 m and costs 27. With 18–26 stamina you still get the shorter roll.
Both protect you for the first 0.20 seconds.

A light attack costs 12 stamina, a heavy attack 22, a jump 10 and guard
8 per second before equipment modifiers. The base pool holds at least
180 and recovers at least 30 per second after a pause. Exhaustion forces
you to walk until 35% has returned.

Press 1 for Vanguard Rush, 2 for Second Wind or 3 for Commanding Aura.
A wall can cut a rush short and a target can move before impact. An ability
pressed up to 0.2 seconds before a blow or leap ends can follow it on
recovery. See [commander abilities](../game/core/commander_ability.h).

### Reading a fight

Incoming chevrons show the direction of an attack. Each contact records
the outcome, direction and body part. The camera, sound and HUD use that
record. A red edge marks damage and bronze marks a block. Fire can light
every edge.

A blow that lands interrupts whoever takes it. If he was still drawing back,
his own attack comes to nothing. A weapon already on its way lands regardless,
and nobody gives up a heavy blow for a light one, so a heavy attack begun in
time beats a quick cut. This holds for you and for every commander you fight.
A crowd cannot stall you this way: soldiers wear down your poise first.

A blow has weight because the body behind it does. Both feet stay planted
while the weapon comes through, and a commander who strikes on the run slows
almost to a stop. Weapon and target hold together for a moment at the point of
contact. A guard drops the whole stance, with the shield up or the spear held
across the body, and a heavy blow drives the man behind it back a step. A light
blow into a shield throws its owner's arm back and hands over the turn.

The game shows no blood and no open wounds, so that younger players can play it.
Fighters are painted figures. A blow knocks the paint off where the edge landed, and
the bare plaster shows there for the rest of the fight.
[Contact marks](../game/systems/combat_system/weapon_contact_marks.cpp) decide
what flies off: plaster from a man, chips from bone and wood, sparks from metal, grit
from a wall.

The figure beside the health bar shows where you took damage. When a part
accounts for about a sixth of your health in wounds, injured legs slow
movement, arms weaken blows, torso wounds slow stamina recovery and head
wounds slow posture recovery. Healing closes wounds as missing health falls.
Enemy commanders follow the same rules.

When a squad surrounds a lone commander, soldiers form rings. The front
ring presses in and the others wait for an opening.
[The engagement code](../game/systems/rpg_combat_system/rpg_combat_processor.cpp)
rotates attackers so the same few soldiers cannot monopolise the fight.
An AI commander with at least half health can accept a duel if you approach
alone and no other forces are close.

Within 17 m of an enemy commander, grave priest, war elephant or named foe, a
stone tablet at the top of the screen shows their name, health and balance. Land
the killing blow in person and the camera closes in briefly as the tablet
changes to _Slain_. The Cinder Warden and a building that your troops attack are
named on the same tablet.
[One rule](../app/world/great_foe.h) decides whose name is on it.

### Champions

A commander called out by a `duel` wave fights you in person, alone or with
the company he brings. He walks in through his gate, salutes, and then looks
for his moment just outside your reach. He circles, steps in for a short
attack and backs off to recover his breath.

What he does with your blows depends on his weapon. A swordsman parries and
guards, a spearman keeps you at the end of his shaft, and an archer leaps
clear and shoots from a distance. Every blow in the same rush makes him more
likely to cover himself. After two he stands behind his guard and strikes
over the first of yours that is spent, so vary your timing. A spent heavy
attack, a broken guard or a missed dodge brings him in at once.

Watch his weapon. A glint and the sound of the draw warn you of a heavy blow,
and he turns more slowly while he gathers it, so a step across his line leaves
him striking at air. An archer whose man has got inside his bow draws a blade.

Heavy blows wear down his balance faster than light ones. When it breaks he
stumbles back and lies open for a moment. As he weakens he waits less
between attacks. [The tactics](../game/systems/duel/duel_tactics.cpp) hold a
style for each weapon, and [the duellist](../game/systems/duel/duellist_system.cpp)
turns them into the same commands a player gives.

### Crossing a city

On foot you can slip between trees, pass between columns and scramble up
hillsides a formation would have to walk around. Space jumps, vaults a low
obstacle or starts a climb. Hold it while running to take obstacles in
sequence. Shift helps with larger gaps.

At a gap, the Jump prompt means the commander can reach a landing. A tap
just before the edge works, and you can steer in the air. A jump just
after stepping off a ledge can still count. Keep running into a hard landing
to roll out of it.

Reach a wall walk by stair, ladder or a climb over the parapet. Steer into
a ledge to catch it. Jump again to spring away from the wall or kick upward.
In an alley you can climb by jumping between walls. A jump near the end of a
pull-up launches you as soon as your feet land. A dodge releases your grip.
Gates cannot be scaled.

Lower your guard and finish an attack before climbing. Climbing costs no
stamina, though a leap to reach the wall does. Running costs stamina only
near an enemy. See [commander movement](PATHFINDING_ARCHITECTURE.md#the-commander-on-foot)
for the landing and collision tests.

### Riding

Approach a saddled horse at a stable or one of your elephants. Press J
within 2.4 m to mount and again to dismount. A stationary horse lets you
step down. A running one carries on briefly after you jump clear. Returning
to army view puts you back on the ground. Plant a rally flag on foot.

A horse moves at 4.4 m/s, or 8.8 m/s with Shift. It can turn in place but
takes wider bends at a gallop. Space jumps and 1 spurs the horse briefly.
Galloping costs no stamina. You can look around, aim up to 75° to either
side, attack and guard. Dodges and shield bashes are unavailable in the saddle.

At speed a horse can knock down infantry, losing pace with each impact.
Levelled spears can stop the horse and throw you. Spears and mounted enemies
can reach the rider. Swords strike the horse and arrows hit whichever body
they meet. The horse has a separate health bar, cannot recover health and
throws you if it falls.

An elephant moves at 2.6 m/s, or 5.4 m/s with Shift. You can turn and shoot
from the howdah above the reach of ground troops. The elephant tramples
enemies, stamps on command and cannot jump. While mounted it responds to
you alone. [Mount profiles](../game/core/commander_ride.cpp) define speed,
turning and impact. [Riding controls](../game/commander/commander_riding.cpp)
handle approach, steering and dismounting.

The small rowing boats at a dock can be taken out the same way. Stand on the
quay beside the stern and press J to step aboard. You steer while two men row,
at 3.2 m/s or 5.2 m/s with Shift. A boat is slow to turn and glides on when you
let go. From its deck you can look around, fight and shoot. Press J near a
quay or a bank to step ashore; out on open water the key is refused. The boat
stays where you leave it. Merchantmen and galleys keep to their berths.
[Boat controls](../game/commander/commander_boating.cpp) handle the step
aboard and ashore. [Sailing](../game/systems/vessel_system.cpp) keeps every
hull off banks, bridges, walls and other hulls.

### Checking a duel

The game records player intent and applies it on simulation ticks. Run
[`scripts/run-rpg-gates.sh`](../scripts/run-rpg-gates.sh) for focused C++
tests and the rendered scenarios in [the RPG manifest](../tools/arena/rpg_gate_manifest.json).
Builds with Qt QuickTest also exercise the input layer, combat marks and
overlay. The [playback routes](../tools/arena/feel/README.md) cover the
camera, movement, live duels and handoff in the game client.

## The commander's weapons

The [weapon catalogue](../assets/data/commanders/weapons.json) lists swords,
spears and bows in three tiers, ordinary, improved and rare. A falcata hits
hard but recovers slowly. A Numidian javelin is quick and short. A sarissa
gives you reach at the cost of handling. Fire burns the target, frost slows
it and venom deals lingering damage. The trade-offs are higher stamina use,
slower swings and lower immediate damage respectively.

[Equipment calculations](../game/systems/commander_equipment.cpp) compare
each weapon with the commander's signature weapon for that slot or the
catalogue default for that family. Damage, speed, stamina use, guard
pressure and bow spread use ratios. Reach, range and the finisher bonus use
differences. You can equip another family, but without training the game
divides damage by 1.2, a reduction of about one sixth. X switches between
a melee weapon and a bow.

A fallen commander drops the equipped weapons. An Iron Sepulcher shrine
awards one weapon per zone. The default table gives a 25% chance of a rare
weapon and a 50% chance of an enchantment. The match seed and zone determine
the draw. [The loot system](../game/systems/commander_loot_system.cpp) reserves
the drop for the side that broke the shrine for 45 seconds. If it cannot
find a reachable spot, it can put the reward straight in that side's pack.

In direct control, press G within 2.2 m to pick up a weapon. The pack holds
12 weapons. Commanders under army control pick up nearby drops automatically.
An AI commander waits eight seconds unless the drop is reserved for its side.
It can equip a better weapon in a family it knows.

Use Drop, right-click or Delete in the equipment panel to leave a weapon
at your feet. Walk away and return before picking it up again. Saves and
replay checkpoints preserve packs and equipped items. Campaign victory
updates the armoury, including drops, so winning the same battle twice
cannot duplicate a weapon. A mission can issue its own kit with
`"campaign_armoury": false`. Skirmishes start with signature weapons.

## Merchants and training

Follow the compass to your nearest market and press Tab near the merchant.
Approach a shop counter from the front and stay within 4 m. An open market
serves in all directions within 6 m. The merchant cannot serve you through a
wall or from the roof. Fountains, quays and stables have no shop.

Each nation sells three different weapons. Both sell a dressing that heals
up to half your maximum health, a bronze shield rim that increases maximum
posture by 25% and a cloak that increases maximum stamina by 25%. Only the
dressing can be bought repeatedly. [The market](../game/systems/commander_market.cpp)
checks range, stock and price when the simulation processes the purchase.
The gold comes from your army's treasury.

Direct attacks against enemy combatants earn 4 XP for a hit that gets past
the shield. Add 16 per soldier felled or 36 for killing an enemy commander.
A single killing blow against a commander therefore earns the first 40 XP
needed for level two. [Progression](../game/core/commander_progression.h)
has seven levels, each after the first granting one skill point.

| Skill        | Requires     | Effect                                  |
| ------------ | ------------ | --------------------------------------- |
| Close combat |              | 10% more melee damage                   |
| Shield drill |              | 20% less posture buildup while blocking |
| Archery      |              | 10% more damage with aimed arrows       |
| Riposte      | Close combat | 0.5 s longer to counter a perfect guard |
| Endurance    | Shield drill | Second Wind restores 20 more stamina    |
| Steady aim   | Archery      | 35% less arrow spread                   |

## Winning and losing

[Maps](../game/systems/victory_rule_builder.cpp) and
[missions](../game/map/mission_victory_rules.cpp) each translate their
conditions into a `VictoryRuleSet`. A mission with `"victory_mode": "any"`
wins when one required objective succeeds. With `"all"` the objectives must
all hold at the same evaluation. Optional objectives record completion
separately. [VictoryService](../game/systems/victory_service.cpp) checks
victory first, then ends the battle if any defeat rule applies.

With the default mission defeat rules, losing your commander ends the battle.
A surviving commander can also lose when the last other troop and the last
barracks are gone. This second rule only activates once you have had another
troop or a barracks. A mission that starts with a lone commander can therefore
begin safely.

The service refreshes a shared summary when a unit spawns or dies or a
barracks changes hands. Timed objectives advance with the simulation. Saves
keep elapsed time, armed rules and objective progress. When adding a condition,
check the [mission format](WORLD_AND_MISSIONS.md), the rule translation,
the events or updates that trigger evaluation and the
[victory tests](../tests/systems/victory_service_test.cpp).
