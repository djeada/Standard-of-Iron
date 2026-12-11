# The Barcid Road scenario notes

The ordered campaign in `assets/campaigns/second_punic_war.json` has eight battles. The strategic map also offers Victumulae. The playthrough suite includes two alternative city defences. All eleven are covered here. The tutorial, standalone supply missions and fictional Sepulcher encounters have separate progression.

## Reading the sources

The chapter references below use [Polybius III](https://penelope.uchicago.edu/Thayer/E/Roman/Texts/Polybius/3%2A.html), [Polybius XV](https://penelope.uchicago.edu/Thayer/E/Roman/Texts/Polybius/15%2A.html), [Livy XXI–XXVI](https://www.gutenberg.org/files/10907/10907-h/10907-h.htm) and [Livy XXX](https://www.gutenberg.org/files/12582/12582-h/12582-h.htm). Both authors wrote after the events. Their numbers, motives and reported speeches deserve particular caution. All game dialogue, supply amounts, arrival times, exact routes and victory checks are inventions. Defeating a commander represents loss of command even when the historical officer survived. The Iron Sepulcher belongs entirely to the fiction.

## Main route

| Mission | Evidence and limits | Player decision and design liberty |
| --- | --- | --- |
| Rhône, 218 BC | Polybius III.42–49 and Livy XXI.26–29 describe a contested landing and a smoke signal. Livy names the Volcae and records competing accounts of the elephant crossing. | Screen against scouts or concentrate at the pontoon. At 40 seconds three Iberian companies arrive behind the guards. Either group can reach the landing marker. The Roman camps and bridges are fictional. Ready rafts represent boats already procured locally. Requiring construction here would leave a force without builders dependent on a later capture. |
| Alps, 218 BC | Polybius III.50–56 and Livy XXI.32–38 describe attacks above the road and work on a broken descent. The precise pass remains disputed. | Split the column between scouting and protecting workers. The first sortie pays food and gold. Only harvesting advances the 400 wood, 175 stone and 135 iron road quota. The quarry economy and paid Roman garrisons are inventions. |
| Ticino, 218 BC | Polybius III.65–66 and Livy XXI.46 describe the cavalry action. Livy reports alternative rescuers of the wounded Scipio. | Choose between riding straight to the camps and fighting two waves for the optional objective. The screen carries supplies. The two camps turn a reconnaissance clash into a pursuit. |
| Trebia, 218 BC | Polybius III.71–74 describes the cold crossing and Mago’s concealed force. His reported numbers are approximate. | Commit the line at the fords, then redirect four companies arriving from cover at 150 seconds. The three assault phases divide one battle into successive commitments. |
| Trasimene, 217 BC | Polybius III.82–85 and Livy XXII.4–6 describe mist and an extended marching column. The precise dispositions along the shore are uncertain. | Choose how much of the ambush force to leave protecting the camp. The rearguard yields provisions. Two waves are optional. Both posts and commanders must fall within the invented twenty-minute window. A warning comes with two minutes left. |
| Cannae, 216 BC | Polybius III.107–117 describes the grain depot, yielding centre and cavalry returning to the rear. Ancient army totals vary. | Contain two fronts together for grain or push for an early capture. The river reserve tests whether a mobile force remains. Three capture sites abstract two historical camps and the battle line. |
| Campania, 216–211 BC | Livy XXIII.2–10 and XXVI.4–6 describe Capua’s alliance and the later Roman siege. | The scenario compresses years into three assaults. Spend recovered building materials between attacks while defending the market district. The successful defence reverses Capua’s eventual fall. |
| Zama, 202 BC | Polybius XV.9–16 describes Scipio’s lanes and the return of the cavalry. The exact battlefield is uncertain. | Keep an escort in reserve as the Numidians return and the northern and Italian columns converge. Clearing four phases is optional. Four camps and two supernatural attacks replace the historical Roman victory with a possible Punic one. |

## Other historical scenarios

| Mission | Evidence and limits | Player decision and design liberty |
| --- | --- | --- |
| Victumulae, winter 218 BC | Livy XXI.57 describes the sack. The linked translation calls the place Victumviae. The account gives no precise fortress plan. | Two engines earn the construction objective. Either combination counts. The double enclosure and relief columns create a choice between pressing uphill and protecting the approach. |
| Hannibal ad Portas, 211 BC | Livy XXVI.7–11 describes the move toward Rome during the siege of Capua. | Play Rome, choosing between a sortie and enduring five assaults. A civic levy arrives before the second attack. The sustained siege is counterfactual. |
| Hannibal Comes Home, 203 BC | Livy XXX.19–20 and 29 describe the recall and African campaign. Hannibal landed at Hadrumetum. | Choose between an early sortie and holding the isthmus through three assaults for the optional objective. A direct defence of Carthage substitutes for the march inland. |

## Verification

Run `build/bin/campaign_tests` for asset validation, rule construction, reinforcement timing and save restoration. Run `build/bin/app_tests --gtest_filter='CampaignPlaythroughTest.*'` from the repository root for the headless scenarios. Read each outcome line separately. Most plans check a minimum amount of progress or survival, and the Alpine plan stays in camp after scouting. A passing test alone cannot establish that the whole campaign is winnable.

Player reinforcements initially guard the commander and accept new orders. They never add an enemy phase. The wave director saves spawned entity IDs so a reload after the signal cannot grant a second detachment. Route markers guide movement without adding permanent victory gates. The city scenarios allow either victory route. All eight main missions require every primary condition.

### Balance observations for issue 1755

The normal headless plans ran each scenario independently with a 25-minute simulation limit. These runs exercise orders, AI and the mission runtime. They do not model equipment carried between battles or human use of the UI.

| Scenario | Observed result | Remaining balance check |
| --- | --- | --- |
| Rhône | Victory at 769 seconds | Try a southern raft approach without the pontoon. |
| Alps | All three quotas delivered and one commander defeated by the limit | Follow the supply phase with an advance on the two remaining posts. |
| Ticino | Victory at 296 seconds | Compare the time cost of clearing the optional waves. |
| Trebia | Camp lost during the second phase | Test keeping Mago near the reserve crossing until the first assault disperses. |
| Victumulae | Commander lost at 734 seconds | The garrison test checks defensive behaviour. A siege plan must also test the upper ward. |
| Trasimene | Camp lost before the mist lifted | Test simultaneous action by the two ambush parties with a guard left at home. |
| Cannae | Commander lost at 546 seconds | Check the retreat route and river reserve with separate control groups. |
| Campania | Camp lost after one phase | Test rebuilding between attacks. |
| Rome | Victory at 700 seconds | Try the full five-assault route. |
| Carthage | Victory at 233 seconds by taking the Roman camp | Try the full five-assault route. |
| Zama | Camp lost at 493 seconds | A more aggressive sortie defeated three commanders but lost Hannibal. Test a dedicated home reserve. |

These observations leave full campaign completion and the relative difficulty of the later missions open. For a human playtest, record the difficulty setting, route, time of each objective, losses, and any stage whose marker persists after the relevant action. Save before each friendly arrival and reload both before and after the trigger to check the UI and unit selection alongside the automated wave-state checks.
