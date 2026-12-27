# The Barcid Road scenario notes

[The Barcid Road](../assets/campaigns/second_punic_war.json) has eight battles. The strategic map also offers Victumulae. The playthrough suite includes two alternative city defences. All eleven are covered here. The tutorial, standalone supply missions and fictional Sepulcher encounters have separate progression.

## Reading the sources

The chapter references below use [Polybius III](https://penelope.uchicago.edu/Thayer/E/Roman/Texts/Polybius/3%2A.html), [Polybius XV](https://penelope.uchicago.edu/Thayer/E/Roman/Texts/Polybius/15%2A.html), [Livy XXI–XXVI](https://www.gutenberg.org/files/10907/10907-h/10907-h.htm) and [Livy XXX](https://www.gutenberg.org/files/12582/12582-h/12582-h.htm). Both authors wrote after the events. Their numbers, motives and reported speeches deserve particular caution. All game dialogue, supply amounts, arrival times, exact routes and victory checks are inventions. Defeating a commander represents loss of command even when the historical officer survived. The Iron Sepulcher belongs entirely to the fiction.

## Main route

### [Rhône, 218 BC](../assets/missions/crossing_the_rhone.json)

Screen against scouts or concentrate at the pontoon. At 40 seconds three Iberian companies arrive behind the guards. Either group can reach the landing marker. The Roman camps and bridges are fictional. Ready rafts represent boats already procured locally. Requiring construction here would leave a force without builders dependent on a later capture.

Polybius III.42–49 and Livy XXI.26–29 describe a contested landing and a smoke signal. Livy names the Volcae and records competing accounts of the elephant crossing.

### [Alps, 218 BC](../assets/missions/crossing_the_alps.json)

Split the column between scouting and protecting workers. The first sortie pays food and gold. Only harvesting advances the 400 wood, 175 stone and 135 iron road quota. The quarry economy and paid Roman garrisons are inventions.

Polybius III.50–56 and Livy XXI.32–38 describe attacks above the road and work on a broken descent. The precise pass remains disputed.

### [Ticino, 218 BC](../assets/missions/battle_of_ticino.json)

Meet Scipio in the open, where he rides ahead of his town with horse and javelins, or make for the camps past him. Once he is dead the consular town belongs to nobody. The reserve camp has a commander of its own and sends two columns. Two waves are optional. The two camps turn a reconnaissance clash into a pursuit.

Polybius III.65–66 and Livy XXI.46 describe the cavalry action. Livy reports alternative rescuers of the wounded Scipio.

### [Trebia, 218 BC](../assets/missions/battle_of_trebia.json)

Commit the line at the fords, then redirect four companies arriving from cover at 150 seconds. The three assault phases divide one battle into successive commitments.

Polybius III.71–74 describes the cold crossing and Mago’s concealed force. His reported numbers are approximate.

### [Trasimene, 217 BC](../assets/missions/battle_of_trasimene.json)

Flaminius rides in the middle of the marching column. Strike it from the ridge and choose how much of the force to leave at the camp. Two waves are optional. The marching town, the shore camp and both commanders must fall within the invented twenty-minute window. A warning comes with two minutes left.

Polybius III.82–85 and Livy XXII.4–6 describe mist and an extended marching column. The precise dispositions along the shore are uncertain.

### [Cannae, 216 BC](../assets/missions/battle_of_cannae.json)

Contain two fronts together for grain or push for an early capture. The river reserve tests whether a mobile force remains. Three capture sites abstract two historical camps and the battle line.

Polybius III.107–117 describes the grain depot, yielding centre and cavalry returning to the rear. Ancient army totals vary.

### [Campania, 216–211 BC](../assets/missions/campania_campaign.json)

The scenario compresses years into three assaults. Between them, spend the purse on Gallic and Iberian warbands and the recovered building materials on walls, and keep the market district standing. The successful defence reverses Capua’s eventual fall.

Livy XXIII.2–10 and XXVI.4–6 describe Capua’s alliance and the later Roman siege.

### [Zama, 202 BC](../assets/missions/battle_of_zama.json)

Keep an escort in reserve as the Numidians return and the northern and Italian columns converge. Clearing four phases is optional. Four camps and two supernatural attacks replace the historical Roman victory with a possible Punic one.

Polybius XV.9–16 describes Scipio’s lanes and the return of the cavalry. The exact battlefield is uncertain.

## Other historical scenarios

### [Victumulae, winter 218 BC](../assets/missions/storming_of_victumulae.json)

Two engines earn the construction objective. Either combination counts. The double enclosure and relief columns create a choice between pressing uphill and protecting the approach.

Livy XXI.57 describes the sack. The linked translation calls the place Victumviae. The account gives no precise fortress plan.

### [Hannibal ad Portas, 211 BC](../assets/missions/hannibal_ad_portas.json)

Play Rome, choosing between a sortie and enduring five assaults. A civic levy arrives before the second attack. The sustained siege is counterfactual.

Livy XXVI.7–11 describes the move toward Rome during the siege of Capua.

### [Hannibal Comes Home, 203 BC](../assets/missions/hannibal_comes_home.json)

March out against the Roman camp or hold the city through all five assaults. Holding the isthmus through the first three completes an optional objective. A direct defence of Carthage substitutes for the march inland.

Livy XXX.19–20 and 29 describe the recall and African campaign. Hannibal landed at Hadrumetum.

## Verification

Run the [campaign suite](../tests/README.md) to check asset loading, rule
construction, reinforcement timing and save restoration. To watch a scripted
commander tackle the Rhône crossing, run the second command from the
repository root after building the tests.

```sh
build/bin/campaign_tests
SOI_PLAYTHROUGH_NARRATE=1 QT_QPA_PLATFORM=offscreen build/bin/app_tests \
  --gtest_filter='CampaignPlaythroughTest.CrossingTheRhoneIsWinnable'
```

The [playthrough test](../tests/core/campaign_playthrough_test.cpp)
uses a [scripted general](../tests/core/campaign_general.h) to attack the
fort, ferry the army across the eastern branch and take the river town.
Change the filter to `'CampaignPlaythroughTest.*'` to run the other
scenarios as well. The current campaign plans allow up to 30 minutes of
simulation time. Victumulae has separate checks for garrison behaviour.

The eight main missions require all primary conditions. Both city defences
allow either victory route. Player reinforcements begin by guarding the
commander and can take new orders. The wave director saves spawned entity
IDs so reloading after a signal cannot create another detachment.

### Balance observations for issue 1755

These earlier runs used a 25-minute limit for each scenario on Normal. They exercised orders, AI and the mission runtime. Each battle started independently, so the results exclude equipment carried over from a previous victory.

| Scenario   | Observed result                                                    | Remaining balance check                                                                              |
| ---------- | ------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------- |
| Rhône      | Victory at 769 seconds                                             | Try a southern raft approach without the pontoon.                                                    |
| Alps       | All three quotas delivered and one commander defeated by the limit | Follow the supply phase with an advance on the two remaining posts.                                  |
| Ticino     | Victory at 296 seconds                                             | Compare the time cost of clearing the optional waves.                                                |
| Trebia     | Camp lost during the second phase                                  | Test keeping Mago near the reserve crossing until the first assault disperses.                       |
| Victumulae | Commander lost at 734 seconds                                      | The garrison test checks defensive behaviour. A siege plan must also test the upper ward.            |
| Trasimene  | Camp lost before the mist lifted                                   | Test simultaneous action by the two ambush parties with a guard left at home.                        |
| Cannae     | Commander lost at 546 seconds                                      | Check the retreat route and river reserve with separate control groups.                              |
| Campania   | Camp lost after one phase                                          | Test rebuilding between attacks.                                                                     |
| Rome       | Victory at 700 seconds                                             | Try the full five-assault route.                                                                     |
| Carthage   | Victory at 233 seconds by taking the Roman camp                    | Try the full five-assault route.                                                                     |
| Zama       | Camp lost at 493 seconds                                           | A more aggressive sortie defeated three commanders but lost Hannibal. Test a dedicated home reserve. |

These observations leave full campaign completion and the relative difficulty of the later missions open. For a human playtest, record the difficulty setting, route, time of each objective, losses, and any stage whose marker persists after the relevant action. Save before each friendly arrival and reload both before and after the trigger to check the UI and unit selection alongside the automated wave-state checks.
