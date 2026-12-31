# Audio Licences

Where every `.ogg` under `assets/audio/` came from, and under what licence. For how the files are used, see [AUDIO_SYSTEM.md](docs/AUDIO_SYSTEM.md).

[`THIRD_PARTY_LICENSES.md`](THIRD_PARTY_LICENSES.md) ships inside every release package and stays authoritative for attribution wording. This page answers the narrower question "where did this file come from, and may we ship it".

## Where the rows come from

Every track in `assets/audio/audio_manifest.json` carries a `provenance` block, and the tables below are rendered from those blocks by `python3 scripts/audio_provenance.py --doc`. `make audio-check` fails when a track has no provenance, when an `.ogg` ships without a manifest entry, or when this page no longer matches the manifest. To add or change a file, edit its provenance block and re-render; never edit the tables by hand.

The blocks were written from the record that produced each file:

| Files                                    | Record                                                                                         |
| ---------------------------------------- | ---------------------------------------------------------------------------------------------- |
| Synthesised cues                         | `RECIPES` in `tools/audio_synth/cues.py`                                                       |
| Recorded beds                            | `BEDS` in `tools/audio_field/sources.py` (`build_beds.py --list`)                              |
| Sliced one-shots                         | `TAKES` in `tools/audio_field/oneshots.py` (`build_oneshots.py --list`)                        |
| Composed battle cues                     | `CUES` in `tools/audio_field/battle.py` (`build_battle.py --list`)                             |
| Commander bow draw and full draw         | OpenAI Sound renders described in `THIRD_PARTY_LICENSES.md`                                    |
| ElevenLabs cues                          | `PLAN`, or `UNNAMED_IMPORTS` for imports older than it, in `tools/audio_import/import_cues.py` |
| ElevenLabs music                         | `BATCHES` in `tools/audio_import/import_music.py`                                              |
| Wolf howls and growls, death cry, voices | `THIRD_PARTY_LICENSES.md`; no recipe for these exists in the tree                              |

`TDC` in the tables is The Designer's Choice UCS Collection by Nicholas A. Judy (`archive.org/details/Designers-Choice-Collection-<VOLUME>`). A sliced one-shot lists every recording its builder may take hits from; a composed cue lists every recording layered into it.

## Obligations

Only `sfx/wildlife/wolf_growl_low.ogg` and `sfx/wildlife/wolf_pack_attack.ogg` need attribution. It is in `THIRD_PARTY_LICENSES.md`, which the AppImage, macOS and Windows packages copy next to the binary:

> Growl recordings from Faragó T, Pongrácz P, Miklósi Á, Huber L, Virányi Z,
> Range F (2010), "Dogs' Expectation about Signalers' Body Size by Virtue of
> Their Growls", PLOS ONE, DOI 10.1371/journal.pone.0015175, supporting audio
> S2 and S3, used under [CC BY 2.5](https://creativecommons.org/licenses/by/2.5).
> Pitched down, trimmed, layered and loudness-normalised for this project.

Replacing either file, or dropping that paragraph from `THIRD_PARTY_LICENSES.md` while either still ships, is what would break the licence.

The ElevenLabs renders were generated under a licence held by the project author that permits commercial use. Everything else is the project's own work, CC0 or public domain. No shipped audio restricts commercial distribution.

## Known gaps

- Six ElevenLabs cues were imported before render names were recorded. `UNNAMED_IMPORTS` in `import_cues.py` records the PR, the date and what each replaced; the render names themselves are gone.
- The voices have no in-tree record beyond the statement in `THIRD_PARTY_LICENSES.md` that the project author recorded all thirty-one.

## Per file

<!-- Rendered by scripts/audio_provenance.py --doc from the manifest's provenance blocks. Edit those, not the tables below. -->

<!-- prettier-ignore-start -->

### Summary

| Licence | Files |
| --- | ---: |
| CC0 1.0 | 163 |
| ElevenLabs licence held by the project author; commercial use permitted | 76 |
| Own work (MIT) | 72 |
| CC Public Domain Mark 1.0 | 22 |
| Public Domain Mark 1.0 | 11 |
| Public domain | 9 |
| CC0 1.0 / Own work (MIT) | 8 |
| Proprietary -- supplied by the project owner | 4 |
| Public Domain Mark 1.0 + CC0 1.0 | 4 |
| CC BY 2.5 (attribution required) | 2 |
| CC0 1.0 / CC Public Domain Mark 1.0 | 2 |
| MIT (project licence) | 2 |
| CC Public Domain Mark 1.0 / CC0 1.0 | 1 |
| CC0 1.0 + Public Domain Mark 1.0 | 1 |
| Public Domain Mark 1.0 + Public domain | 1 |
| Supplied by the project owner | 1 |

### `ambience/`

| File | Origin | Licence |
| --- | --- | --- |
| `alpine_mountain_pass.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Pic du Canigou, France, 'Sound of Wind on top of the Canigou Mountain' | Public Domain Mark 1.0 |
| `arena_interior.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Pic du Canigou, France, 'Sound of Wind on top of the Canigou Mountain'; radio aporee ::: maps, Aristotelous Square, Thessaloniki, Greece, 'piazza'; radio aporee ::: maps, 'Pigeons and Others' | CC Public Domain Mark 1.0 |
| `battlefield_dry_wind_distant_march_01.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, 'dry hillside, parched wind'; TDC FOOTSTEPS, '…MCU_Running, Rocky Road' | Public Domain Mark 1.0 + CC0 1.0 |
| `battlefield_dry_wind_distant_march_02.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, 'dry hillside, parched wind'; TDC FOOTSTEPS, '…CU_Footsteps, Rocky Surface' | Public Domain Mark 1.0 + CC0 1.0 |
| `burning_village_aftermath.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Machar municipal landfill, Canada, 'Refuse pile burning'; radio aporee ::: maps, Tyneham, UK, 'Jackdaws, Rooks and Crows'; radio aporee ::: maps, Pic du Canigou, France, 'Sound of Wind on top of the Canigou Mountain' | Public Domain Mark 1.0 |
| `camp_fire_night.ogg` | Cut by `tools/audio_field/build_beds.py` from Wikimedia Commons, File:Dry grass burning in open fireplace.ogg, by ezwa | Public domain |
| `carthage_war_camp_01.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Fès, Morocco, 'Médina de Fes Déambulation - Ambiance'; radio aporee ::: maps, Buryanek State Recreation Area, 'Camp Fire'; radio aporee ::: maps, Fès, Morocco, 'les tailleurs sur marbre' | Public Domain Mark 1.0 |
| `carthage_war_camp_02.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Fès, Morocco, 'Médina de Fes Déambulation - Ambiance'; radio aporee ::: maps, Dartington, Devon, UK, 'soundcamp2015dartington crackling fire'; radio aporee ::: maps, Siegburg, Germany, 'Blacksmith on the medieval Christmas market' | Public Domain Mark 1.0 |
| `city_garden_day.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Metzler Park, Frankfurt am Main, Germany, 'fountain'; radio aporee ::: maps, Planina Razor, Tolmin, Slovenia, 'Birds in forest' | CC Public Domain Mark 1.0 |
| `city_garden_dusk.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Metzler Park, Frankfurt am Main, Germany, 'fountain'; radio aporee ::: maps, Pod Lipą, Borsuki, Poland, '(835a AB) midnight crickets'; radio aporee ::: maps, Planina Razor, Tolmin, Slovenia, 'Birds in forest' | CC Public Domain Mark 1.0 |
| `city_square_crowd.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Aristotelous Square, Thessaloniki, Greece, 'piazza'; radio aporee ::: maps, Villars-sur-Var, France, 'Relaxed weekend café ambience'; radio aporee ::: maps, Fès, Morocco, 'Médina de Fes Déambulation - Ambiance' | CC Public Domain Mark 1.0 |
| `city_street_day.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Fès, Morocco, 'Médina de Fes Déambulation - Ambiance'; radio aporee ::: maps, Strada Bucur, Bucharest, Romania, 'Parada Foundation Courtyard'; The Designer's Choice UCS Collection - FOOTSTEPS, 'FEETHmn-…CU_Footsteps, Rocky Surface', by Nicholas A. Judy | CC Public Domain Mark 1.0 / CC0 1.0 |
| `city_street_night.ogg` | Cut by `tools/audio_field/build_beds.py` from The Designer's Choice UCS Collection - AMBIENCES, 'AMBAir-Samsung Galaxy Smartphone, MCU_Quiet, Nighttime', by Nicholas A. Judy; radio aporee ::: maps, 'dry hillside, parched wind'; radio aporee ::: maps, Pod Lipą, Borsuki, Poland, '(835a AB) midnight crickets' | CC0 1.0 / CC Public Domain Mark 1.0 |
| `colosseum_crowd.ogg` | Edited by `tools/audio_field/build_arena.py` from [Football Crowd - Reaction To Goal](https://freesound.org/people/D.jones/sounds/528799/) by D.jones | CC0 1.0 |
| `desert_army_march.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Cafe Tissardmine, Morocco, 'Desert Wind'; TDC FOOTSTEPS, '…MCU_Running, Rocky Road' | Public Domain Mark 1.0 + CC0 1.0 |
| `drill_field.ogg` | Cut from radio aporee Pic du Canigou wind, Buryanek camp fire, Siegburg smithy & TDC chains (Public Domain / CC0 1.0) | CC0 1.0 / CC Public Domain Mark 1.0 |
| `forest_ambush.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Planina Razor, Tolmin, Slovenia, 'Birds in forest'; TDC WIND, 'CU_Thru Trees, Rustling, Faint Crickets' | Public Domain Mark 1.0 + CC0 1.0 |
| `livestock_market.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Artashat, Armenia, 'Cattle Market near Artashat, Armenia'; radio aporee ::: maps, Samaria Gorge, Crete, Greece, 'sheep afternoon' | CC Public Domain Mark 1.0 |
| `mediterranean_city_market.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Dalyan, Muğla Province, Turkey, 'Dalyan market chatter'; radio aporee ::: maps, Fès, Morocco, 'Médina de Fes Déambulation - Ambiance'; radio aporee ::: maps, Fès, Morocco, 'les tailleurs sur marbre' | Public Domain Mark 1.0 |
| `mediterranean_harbor.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Rovinj, Croatia, 'seagulls and old people'; radio aporee ::: maps, Piazza del Porto, La Caletta, Italy, 'noon port ambience'; radio aporee ::: maps, Oileán Chléire, Ireland, 'North Harbour, Cape Clear Island' | Public Domain Mark 1.0 |
| `mediterranean_plains.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Dörflis, Naturpark Haßberge, Germany, 'Wild Meadow Summer'; radio aporee ::: maps, Pic du Canigou, France, 'Sound of Wind on top of the Canigou Mountain' | Public Domain Mark 1.0 |
| `mountain_camp_night.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Pod Lipą, Borsuki, Poland, '(835a AB) midnight crickets'; Wikimedia Commons, File:Dry grass burning in open fireplace.ogg, by ezwa | Public Domain Mark 1.0 + Public domain |
| `quay_work.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Oileán Chléire, Ireland, 'North Harbour, Cape Clear Island'; radio aporee ::: maps, St. George, Staten Island, USA, 'Waves, ships, and pontoons'; radio aporee ::: maps, Rovinj, Croatia, 'seagulls and old people' | CC Public Domain Mark 1.0 |
| `river_crossing.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Joneliškės, Lithuania, 'river Viesa' | Public Domain Mark 1.0 |
| `roman_army_camp_01.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Hosingen, Luxembourg, 'summer fair, forging stand'; radio aporee ::: maps, Rolley Lake Trail, Mission, BC, Canada, 'Campfire at dusk'; radio aporee ::: maps, Dalyan, Muğla Province, Turkey, 'Dalyan market chatter' | Public Domain Mark 1.0 |
| `roman_army_camp_02.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Siegburg, Germany, 'Blacksmith on the medieval Christmas market'; radio aporee ::: maps, Buryanek State Recreation Area, 'Camp Fire'; radio aporee ::: maps, Hosingen, Luxembourg, 'summer fair, forging stand' | Public Domain Mark 1.0 |
| `roman_road.ogg` | Cut by `tools/audio_field/build_beds.py` from TDC FOOTSTEPS, '…CU_Footsteps, Rocky Surface'; radio aporee ::: maps, 'dry hillside, parched wind' | CC0 1.0 + Public Domain Mark 1.0 |
| `siege_camp.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Koforidua, Ghana, 'Birds and a hammering Carpenter'; radio aporee ::: maps, Hosingen, Luxembourg, 'summer fair, forging stand'; radio aporee ::: maps, Fès, Morocco, 'les tailleurs sur marbre' | Public Domain Mark 1.0 |
| `stone_tunnel.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, Tiergarten, Berlin, Germany, 'In the Tunnels of the Victory Column in Berlin'; radio aporee ::: maps, Tomar, Portugal, 'phasing water drain' | CC Public Domain Mark 1.0 |
| `storm.ogg` | Cut by `tools/audio_field/build_beds.py` from Own recording, Karlsruhe, 16 July 2026 | Own work (MIT) |
| `temple_precinct.ogg` | Cut by `tools/audio_field/build_beds.py` from radio aporee ::: maps, 'dry hillside, parched wind'; radio aporee ::: maps, Fès, Morocco, 'Médina de Fes Déambulation - Ambiance'; radio aporee ::: maps, Tyneham, UK, 'Jackdaws, Rooks and Crows' | CC Public Domain Mark 1.0 |
| `weather_rain.ogg` | Cut by `tools/audio_field/build_beds.py` from TDC RAIN, 'CU_Raining' | CC0 1.0 |
| `weather_snow.ogg` | Cut by `tools/audio_field/build_beds.py` from TDC WIND, 'CU_Blizzard, Old Recording' | CC0 1.0 |

### `music/arena/`

| File | Origin | Licence |
| --- | --- | --- |
| `hannibal.ogg` | Edited by `tools/audio_field/build_arena.py` from the project track `music.combat.siege_at_dawn` | ElevenLabs licence held by the project author; commercial use permitted |
| `hanno.ogg` | Edited by `tools/audio_field/build_arena.py` from the project track `music.base.march_of_the_old_gods` | ElevenLabs licence held by the project author; commercial use permitted |
| `hasdrubal.ogg` | Edited by `tools/audio_field/build_arena.py` from the project track `music.combat.dust_of_cannae` | ElevenLabs licence held by the project author; commercial use permitted |
| `unburied.ogg` | Edited by `tools/audio_field/build_arena.py` from the project track `music.event.skeletons_awaken` | ElevenLabs licence held by the project author; commercial use permitted |

### `music/base/`

| File | Origin | Licence |
| --- | --- | --- |
| `base_ancient_peak_fires.ogg` | ElevenLabs render `Ancient_Peak_Fires_2026-08-28T210704`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `base_ancient_preparations.ogg` | ElevenLabs render `Ancient_Preparations_2026-08-28T205218`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `base_campfire_shadows_carthage.ogg` | ElevenLabs render `Campfire_Shadows_of_Carthage_2026-08-28T204014`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `base_echoes_ancient_outpost.ogg` | ElevenLabs render `Echoes_of_the_Ancient_Outpost_2026-08-28T210704`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `base_hearth_and_harbor.ogg` | ElevenLabs render `Hearth_and_Harbor_of_Old_2026-08-28T204417`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `base_legion_at_dusk.ogg` | ElevenLabs render `Echoes_of_the_Legion_at_Dusk_2026-08-28T205219`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `base_march_of_the_old_gods.ogg` | ElevenLabs render `March_of_the_Old_Gods_2026-09-01T083738`, batch `2026-09-iron` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `base_sentinels_of_the_peak.ogg` | ElevenLabs render `Sentinels_of_the_Peak_2026-08-28T210721`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `base_sunlight_olive_groves.ogg` | ElevenLabs render `Sunlight_Over_the_Olive_Groves_2026-08-28T204417`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `base_uneasy_rest_punic_camp.ogg` | ElevenLabs render `Uneasy_Rest_at_the_Punic_Camp_2026-08-28T204959`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `base_uneasy_rest_punic_camp_alt.ogg` | ElevenLabs render `Uneasy_Rest_at_the_Punic_Camp_2026-08-28T204014`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |

### `music/campaign/`

| File | Origin | Licence |
| --- | --- | --- |
| `campaign_crossing_of_the_alps.ogg` | ElevenLabs render `The_Crossing_of_the_Alps_2026-08-28T204617`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `campaign_hannibals_ascent.ogg` | ElevenLabs render `Hannibals_Ascent_2026-08-28T204617`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |

### `music/combat/`

| File | Origin | Licence |
| --- | --- | --- |
| `combat_carthaginian_dust.ogg` | ElevenLabs render `Carthaginian_Dust_2026-08-28T205446`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `combat_cavalry_of_carthage.ogg` | ElevenLabs render `Cavalry_of_Carthage_2026-08-28T205444`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `combat_dust_of_cannae.ogg` | ElevenLabs render `The_Dust_of_Cannae_2026-08-28T210020`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `combat_dust_of_trasimene.ogg` | ElevenLabs render `Dust_of_Trasimene_2026-08-28T210020`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `combat_last_defensive_wall.ogg` | ElevenLabs render `The_Last_Defensive_Wall_2026-08-28T210210`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `combat_shield_wall_at_dusk.ogg` | ElevenLabs render `The_Shield_Wall_at_Dusk_2026-08-28T210210`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `combat_siege_at_dawn.ogg` | ElevenLabs render `Siege_at_Dawn_2026-09-01T083842`, batch `2026-09-iron` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |

### `music/events/`

| File | Origin | Licence |
| --- | --- | --- |
| `skeletons_awaken.ogg` | ElevenLabs render `Guardians_of_the_Forest_Throne_2026-08-29T075035`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |

### `music/menu/`

| File | Origin | Licence |
| --- | --- | --- |
| `main_theme_iron_kingdom.ogg` | ElevenLabs render `Iron_Kingdom_2026-09-01T083636`, batch `2026-09-iron` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `main_theme_standard_of_iron.ogg` | ElevenLabs render `Standard_of_Iron_Main_Theme_2026-08-28T210251`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `main_theme_standard_of_iron_alt.ogg` | ElevenLabs render `Standard_of_Iron_Main_Theme_ALT`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |

### `music/stingers/`

| File | Origin | Licence |
| --- | --- | --- |
| `defeat_echo.ogg` | ElevenLabs render `Echo_of_Defeat_2026-08-28T210512`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `defeat_quiet_field.ogg` | ElevenLabs render `The_Quiet_Field_2026-08-28T210427`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `defeat_tragic_silence_field.ogg` | ElevenLabs render `Tragic_Silence_on_the_Field_2026-08-28T210427`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `retreat_signal_into_wind.ogg` | ElevenLabs render `Signal_Into_Wind_2026-08-28T210511`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `victory_carthage_triumph.ogg` | ElevenLabs render `Triumph_of_Carthage_2026-08-28T210547`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `victory_fanfare.ogg` | ElevenLabs render `The_Gates_of_Carthage_2026-08-28T210547`, batch `2026-08-punic` of `tools/audio_import/import_music.py` | ElevenLabs licence held by the project author; commercial use permitted |

### `sfx/alerts/`

| File | Origin | Licence |
| --- | --- | --- |
| `commander_message.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |
| `enemy_reinforcements_warning.ogg` | ElevenLabs render `Horn_of_the_Enemy`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `enemy_spotted_horn.ogg` | Composed by `tools/audio_field/build_battle.py` from Wikimedia Commons, 'File:Hunting horn tone.ogg', by Alon-De-Lon | CC0 1.0 |
| `low_resources_click.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |
| `objective_complete.ogg` | ElevenLabs render imported in #1366; its name was not kept (`UNNAMED_IMPORTS`) | ElevenLabs licence held by the project author; commercial use permitted |
| `objective_failed.ogg` | ElevenLabs render `Objective_Failed`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `population_limit_horn.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |
| `reinforcements_arrived.ogg` | Composed by `tools/audio_field/build_battle.py` from Wikimedia Commons, 'File:Hunting horn tone.ogg', by Alon-De-Lon | CC0 1.0 |
| `unit_lost.ogg` | ElevenLabs render `Unit_Lost_Signal`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |

### `sfx/arena/`

| File | Origin | Licence |
| --- | --- | --- |
| `bout_won.ogg` | Edited by `tools/audio_field/build_arena.py` from [Millerntor Stadium Crowd Reaction, Excited](https://freesound.org/people/itmightgetloud/sounds/829453/) and [Millerntor Stadium Crowd Reaction, General Ambience](https://freesound.org/people/itmightgetloud/sounds/829454/) by Philipp Feit | CC0 1.0 |
| `challenge.ogg` | Edited by `tools/audio_field/build_arena.py` from the project's drum and horn `sfx.order.stop` and `sfx.order.attack` | ElevenLabs licence held by the project author; commercial use permitted |
| `cheer.ogg` | Edited by `tools/audio_field/build_arena.py` from [Millerntor Stadium Crowd Reaction, Excited](https://freesound.org/people/itmightgetloud/sounds/829453/) by Philipp Feit | CC0 1.0 |
| `cheer_alt.ogg` | Edited by `tools/audio_field/build_arena.py` from [Millerntor Stadium Crowd Reaction, Chance Missed](https://freesound.org/people/itmightgetloud/sounds/829452/) by Philipp Feit | CC0 1.0 |
| `defeat.ogg` | Edited by `tools/audio_field/build_arena.py` from [Millerntor Stadium Crowd Reaction, Chance Missed](https://freesound.org/people/itmightgetloud/sounds/829452/) by Philipp Feit | CC0 1.0 |
| `entrance.ogg` | Edited by `tools/audio_field/build_arena.py` from [Millerntor Stadium Crowd Reaction, Excited](https://freesound.org/people/itmightgetloud/sounds/829453/) by Philipp Feit | CC0 1.0 |
| `first_blow.ogg` | Edited by `tools/audio_field/build_arena.py` from [Millerntor Stadium Crowd Reaction, Excited](https://freesound.org/people/itmightgetloud/sounds/829453/) by Philipp Feit | CC0 1.0 |
| `gasp.ogg` | Edited by `tools/audio_field/build_arena.py` from [Millerntor Stadium Crowd Reaction, Chance Missed](https://freesound.org/people/itmightgetloud/sounds/829452/) by Philipp Feit | CC0 1.0 |
| `gasp_alt.ogg` | Edited by `tools/audio_field/build_arena.py` from [Millerntor Stadium Crowd Reaction, Chance Missed](https://freesound.org/people/itmightgetloud/sounds/829452/) by Philipp Feit | CC0 1.0 |
| `gate_close.ogg` | Edited by `tools/audio_field/build_arena.py` from the project's CC0 door and bolt recordings `sfx.city.door_close_01`, `sfx.city.door_close_03` and `sfx.order.gate_mode` | CC0 1.0 |
| `gate_open.ogg` | Edited by `tools/audio_field/build_arena.py` from the project's CC0 door and bolt recordings `sfx.city.door_close_01`, `sfx.city.door_close_03` and `sfx.order.gate_mode` | CC0 1.0 |
| `last_stand.ogg` | Edited by `tools/audio_field/build_arena.py` from [Millerntor Stadium Crowd Reaction, Excited](https://freesound.org/people/itmightgetloud/sounds/829453/) by Philipp Feit | CC0 1.0 |
| `panic.ogg` | Edited by `tools/audio_field/build_arena.py` from [Millerntor Stadium Crowd Reaction, Chance Missed](https://freesound.org/people/itmightgetloud/sounds/829452/) by Philipp Feit | CC0 1.0 |
| `parry.ogg` | Edited by `tools/audio_field/build_arena.py` from [Millerntor Stadium Crowd Reaction, General Ambience](https://freesound.org/people/itmightgetloud/sounds/829454/) by Philipp Feit | CC0 1.0 |

### `sfx/build/`

| File | Origin | Licence |
| --- | --- | --- |
| `building_burning.ogg` | ElevenLabs render `Timber_Structure_Inferno`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `building_destroyed.ogg` | ElevenLabs render `Turns_to_Rubble`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `construction_complete.ogg` | ElevenLabs render imported in #1366; its name was not kept (`UNNAMED_IMPORTS`) | ElevenLabs licence held by the project author; commercial use permitted |
| `construction_started.ogg` | ElevenLabs render imported in #1366; its name was not kept (`UNNAMED_IMPORTS`) | ElevenLabs licence held by the project author; commercial use permitted |
| `gate_close.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC DOORS, 'CU_Two, Long'; TDC DOORS, 'CU_Shed, Open, Close'; TDC DOORS, 'CU_Door Lock, Locking, Unlocking' | CC0 1.0 |
| `gate_open.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC DOORS, 'CU_Two, Long'; TDC DOORS, 'CU_Shed, Open, Close' | CC0 1.0 |
| `placement_begin.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC CLOTH, 'CU_Flag, Large, Flapping'; TDC WOOD, 'CU_Board Drop 03' | CC0 1.0 |
| `placement_confirmed.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |
| `placement_rejected.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |
| `unit_queued.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC PAPER, 'CU_Paper, Punch, Rip' | CC0 1.0 |
| `unit_queued_v2.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC PAPER, 'CU_Card' | CC0 1.0 |
| `unit_ready_bell.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |

### `sfx/city/`

| File | Origin | Licence |
| --- | --- | --- |
| `cart_wheels_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - VEHICLES, 'VEHWagn-CU_Stagecoach Pass By', by Nicholas A. Judy | CC0 1.0 |
| `cart_wheels_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - VEHICLES, 'VEHWagn-CU_Stagecoach Pass By', by Nicholas A. Judy | CC0 1.0 |
| `cart_wheels_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - VEHICLES, 'VEHWagn-CU_Stagecoach Pass By', by Nicholas A. Judy | CC0 1.0 |
| `dog_bark_distant_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ANIMALS, 'ANMLDog-Samsung Galaxy Smartphone, Distant_Rottweiler Puppies, Howling, Barking, Thru Window', by Nicholas A. Judy; The Designer's Choice UCS Collection - ANIMALS, 'ANMLDog-Samsung Galaxy Smartphone, CU_Large Dog, Barking', by Nicholas A. Judy | CC0 1.0 |
| `dog_bark_distant_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ANIMALS, 'ANMLDog-Samsung Galaxy Smartphone, Distant_Rottweiler Puppies, Howling, Barking, Thru Window', by Nicholas A. Judy; The Designer's Choice UCS Collection - ANIMALS, 'ANMLDog-Samsung Galaxy Smartphone, CU_Large Dog, Barking', by Nicholas A. Judy | CC0 1.0 |
| `dog_bark_distant_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ANIMALS, 'ANMLDog-Samsung Galaxy Smartphone, Distant_Rottweiler Puppies, Howling, Barking, Thru Window', by Nicholas A. Judy; The Designer's Choice UCS Collection - ANIMALS, 'ANMLDog-Samsung Galaxy Smartphone, CU_Large Dog, Barking', by Nicholas A. Judy | CC0 1.0 |
| `dog_bark_distant_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ANIMALS, 'ANMLDog-Samsung Galaxy Smartphone, Distant_Rottweiler Puppies, Howling, Barking, Thru Window', by Nicholas A. Judy; The Designer's Choice UCS Collection - ANIMALS, 'ANMLDog-Samsung Galaxy Smartphone, CU_Large Dog, Barking', by Nicholas A. Judy | CC0 1.0 |
| `door_close_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - DOORS, 'DOORWood-Samsung Galaxy Smartphone, CU_Shed, Open, Close', by Nicholas A. Judy; The Designer's Choice UCS Collection - DOORS, 'DOORWood-Samsung Galaxy Smartphone, CU_Close, Reverberant', by Nicholas A. Judy; The Designer's Choice UCS Collection - DOORS, 'DOORWood-Samsung Galaxy Smartphone, CU_French Double Door, Open, Close', by Nicholas A. Judy; The Designer's Choice UCS Collection - DOORS, 'DOORAntq-Samsung Galaxy Smartphone, CU_Wooden Treasure Chest Close', by Nicholas A. Judy | CC0 1.0 |
| `door_close_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - DOORS, 'DOORWood-Samsung Galaxy Smartphone, CU_Shed, Open, Close', by Nicholas A. Judy; The Designer's Choice UCS Collection - DOORS, 'DOORWood-Samsung Galaxy Smartphone, CU_Close, Reverberant', by Nicholas A. Judy; The Designer's Choice UCS Collection - DOORS, 'DOORWood-Samsung Galaxy Smartphone, CU_French Double Door, Open, Close', by Nicholas A. Judy; The Designer's Choice UCS Collection - DOORS, 'DOORAntq-Samsung Galaxy Smartphone, CU_Wooden Treasure Chest Close', by Nicholas A. Judy | CC0 1.0 |
| `door_close_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - DOORS, 'DOORWood-Samsung Galaxy Smartphone, CU_Shed, Open, Close', by Nicholas A. Judy; The Designer's Choice UCS Collection - DOORS, 'DOORWood-Samsung Galaxy Smartphone, CU_Close, Reverberant', by Nicholas A. Judy; The Designer's Choice UCS Collection - DOORS, 'DOORWood-Samsung Galaxy Smartphone, CU_French Double Door, Open, Close', by Nicholas A. Judy; The Designer's Choice UCS Collection - DOORS, 'DOORAntq-Samsung Galaxy Smartphone, CU_Wooden Treasure Chest Close', by Nicholas A. Judy | CC0 1.0 |
| `door_close_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - DOORS, 'DOORWood-Samsung Galaxy Smartphone, CU_Shed, Open, Close', by Nicholas A. Judy; The Designer's Choice UCS Collection - DOORS, 'DOORWood-Samsung Galaxy Smartphone, CU_Close, Reverberant', by Nicholas A. Judy; The Designer's Choice UCS Collection - DOORS, 'DOORWood-Samsung Galaxy Smartphone, CU_French Double Door, Open, Close', by Nicholas A. Judy; The Designer's Choice UCS Collection - DOORS, 'DOORAntq-Samsung Galaxy Smartphone, CU_Wooden Treasure Chest Close', by Nicholas A. Judy | CC0 1.0 |
| `forge_hammer_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from radio aporee ::: maps, Hosingen, Luxembourg, 'summer fair, forging stand'; radio aporee ::: maps, Siegburg, Germany, 'Blacksmith on the medieval Christmas market' | CC Public Domain Mark 1.0 |
| `forge_hammer_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from radio aporee ::: maps, Hosingen, Luxembourg, 'summer fair, forging stand'; radio aporee ::: maps, Siegburg, Germany, 'Blacksmith on the medieval Christmas market' | CC Public Domain Mark 1.0 |
| `forge_hammer_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from radio aporee ::: maps, Hosingen, Luxembourg, 'summer fair, forging stand'; radio aporee ::: maps, Siegburg, Germany, 'Blacksmith on the medieval Christmas market' | CC Public Domain Mark 1.0 |
| `forge_hammer_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from radio aporee ::: maps, Hosingen, Luxembourg, 'summer fair, forging stand'; radio aporee ::: maps, Siegburg, Germany, 'Blacksmith on the medieval Christmas market' | CC Public Domain Mark 1.0 |
| `hawker_call_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from radio aporee ::: maps, Zehlendorf, Berlin, Germany, 'Strawberries market vendor'; radio aporee ::: maps, Dalyan, Muğla Province, Turkey, 'Dalyan market chatter' | CC Public Domain Mark 1.0 |
| `hawker_call_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from radio aporee ::: maps, Zehlendorf, Berlin, Germany, 'Strawberries market vendor'; radio aporee ::: maps, Dalyan, Muğla Province, Turkey, 'Dalyan market chatter' | CC Public Domain Mark 1.0 |
| `hawker_call_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from radio aporee ::: maps, Zehlendorf, Berlin, Germany, 'Strawberries market vendor'; radio aporee ::: maps, Dalyan, Muğla Province, Turkey, 'Dalyan market chatter' | CC Public Domain Mark 1.0 |
| `hawker_call_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from radio aporee ::: maps, Zehlendorf, Berlin, Germany, 'Strawberries market vendor'; radio aporee ::: maps, Dalyan, Muğla Province, Turkey, 'Dalyan market chatter' | CC Public Domain Mark 1.0 |
| `hawker_call_05.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from radio aporee ::: maps, Zehlendorf, Berlin, Germany, 'Strawberries market vendor'; radio aporee ::: maps, Dalyan, Muğla Province, Turkey, 'Dalyan market chatter' | CC Public Domain Mark 1.0 |
| `hawker_call_06.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from radio aporee ::: maps, Zehlendorf, Berlin, Germany, 'Strawberries market vendor'; radio aporee ::: maps, Dalyan, Muğla Province, Turkey, 'Dalyan market chatter' | CC Public Domain Mark 1.0 |
| `temple_bell_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - BELLS, 'BELLGong-Blue Snowball Microphone, CU_Metal, Ringing, Various', by Nicholas A. Judy; The Designer's Choice UCS Collection - BELLS, 'BELLLrg-Samsung Galaxy Smartphone, CU_Rope Hung Bell, Ringing', by Nicholas A. Judy | CC0 1.0 |
| `temple_bell_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - BELLS, 'BELLGong-Blue Snowball Microphone, CU_Metal, Ringing, Various', by Nicholas A. Judy; The Designer's Choice UCS Collection - BELLS, 'BELLLrg-Samsung Galaxy Smartphone, CU_Rope Hung Bell, Ringing', by Nicholas A. Judy | CC0 1.0 |
| `water_splash_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - WATER, 'WATRSplsh-Samsung Galaxy Smartphone, CU_Water, Splash, Small', by Nicholas A. Judy; The Designer's Choice UCS Collection - WATER, 'WATRSplsh-Samsung Galaxy Smartphone, CU_Water, Jump In, Splash', by Nicholas A. Judy | CC0 1.0 |
| `water_splash_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - WATER, 'WATRSplsh-Samsung Galaxy Smartphone, CU_Water, Splash, Small', by Nicholas A. Judy; The Designer's Choice UCS Collection - WATER, 'WATRSplsh-Samsung Galaxy Smartphone, CU_Water, Jump In, Splash', by Nicholas A. Judy | CC0 1.0 |
| `water_splash_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - WATER, 'WATRSplsh-Samsung Galaxy Smartphone, CU_Water, Splash, Small', by Nicholas A. Judy; The Designer's Choice UCS Collection - WATER, 'WATRSplsh-Samsung Galaxy Smartphone, CU_Water, Jump In, Splash', by Nicholas A. Judy | CC0 1.0 |

### `sfx/combat/`

| File | Origin | Licence |
| --- | --- | --- |
| `ability_refused.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC METAL, 'Metal, Clang, Dull, Quiet' | CC0 1.0 |
| `aftermath_battlefield.ogg` | Composed from catalogued CC0 / Public Domain field & foley recordings (`tools/audio_field`) and `tools/audio_synth` physical synthesis | CC0 1.0 / Own work (MIT) |
| `armour_hit_01.ogg` | Recorded import supplied by the project owner, generated with ElevenLabs sound effects on 2026-09-17 and converted to Vorbis; it replaces the composed CC0 cue that was here; retoned by `tools/audio_field/soften_hits.py` | Proprietary -- supplied by the project owner |
| `armour_hit_02.ogg` | Recorded import supplied by the project owner, generated with ElevenLabs sound effects on 2026-09-17 and converted to Vorbis; it replaces the composed CC0 cue that was here; retoned by `tools/audio_field/soften_hits.py` | Proprietary -- supplied by the project owner |
| `army_march_dirt_mass.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FOOTSTEPS, 'MCU_Running, Rocky Road'; TDC FOOTSTEPS, 'MCU_Footsteps, On Grass' | CC0 1.0 |
| `army_retreat_panic.ogg` | Composed from catalogued CC0 / Public Domain field & foley recordings (`tools/audio_field`) and `tools/audio_synth` physical synthesis | CC0 1.0 / Own work (MIT) |
| `arrow_impact_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WOOD, 'CU_Board Drop 03'; TDC WOOD, 'CU_Board Drop 04'; TDC WOOD, 'CU_Board Drop 05' | CC0 1.0 |
| `arrow_impact_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WOOD, 'CU_Board Drop 03'; TDC WOOD, 'CU_Board Drop 04'; TDC WOOD, 'CU_Board Drop 05' | CC0 1.0 |
| `arrow_impact_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WOOD, 'CU_Board Drop 03'; TDC WOOD, 'CU_Board Drop 04'; TDC WOOD, 'CU_Board Drop 05' | CC0 1.0 |
| `arrows_many_overhead.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC SWOOSHES, 'MCU_Swishes, Medium Low'; TDC SWOOSHES, 'CU_Fly By, Short' | CC0 1.0 |
| `arrows_overhead_dark.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC SWOOSHES, 'CU_Swishes, Big, Low' | CC0 1.0 |
| `battlefield_crowd_chaos.ogg` | Composed from catalogued CC0 / Public Domain field & foley recordings (`tools/audio_field`) and `tools/audio_synth` physical synthesis | CC0 1.0 / Own work (MIT) |
| `battlefield_distant_mass_01.ogg` | Composed from catalogued CC0 / Public Domain field & foley recordings (`tools/audio_field`) and `tools/audio_synth` physical synthesis | CC0 1.0 / Own work (MIT) |
| `blade_bite_01.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FIGHT, 'CU_Boxing Glove Hits'; TDC CLOTH, 'CU_Swish, Impact, Fight'; TDC PAPER, 'CU_Paper, Punch, Rip' | CC0 1.0 |
| `blade_bite_02.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FIGHT, 'CU_Boxing Glove Hits'; TDC CLOTH, 'CU_Swish, Impact, Fight'; TDC PAPER, 'CU_Paper, Punch, Rip' | CC0 1.0 |
| `blade_bite_03.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FIGHT, 'CU_Boxing Glove Hits'; TDC CLOTH, 'CU_Swish, Impact, Fight'; TDC PAPER, 'CU_Paper, Punch, Rip' | CC0 1.0 |
| `blade_bite_04.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FIGHT, 'CU_Boxing Glove Hits'; TDC CLOTH, 'CU_Swish, Impact, Fight'; TDC PAPER, 'CU_Paper, Punch, Rip' | CC0 1.0 |
| `blade_clash_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WEAPONS, 'Sword, Hits, Scrapes, Shings'; retoned by `tools/audio_field/soften_hits.py` | CC0 1.0 |
| `blade_clash_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WEAPONS, 'Sword, Hits, Scrapes, Shings'; retoned by `tools/audio_field/soften_hits.py` | CC0 1.0 |
| `blade_clash_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WEAPONS, 'Sword, Hits, Scrapes, Shings'; retoned by `tools/audio_field/soften_hits.py` | CC0 1.0 |
| `blade_clash_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WEAPONS, 'Sword, Hits, Scrapes, Shings'; retoned by `tools/audio_field/soften_hits.py` | CC0 1.0 |
| `body_blow_01.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FIGHT, 'CU_Boxing Glove Hits' | CC0 1.0 |
| `body_blow_02.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FIGHT, 'CU_Boxing Glove Hits' | CC0 1.0 |
| `bone_crack_01.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC GORE, 'MCU_Breaking Bones, Simulated Using Celery Sticks'; TDC WOOD, 'CU_Stick, Small, Breaks, X3' | CC0 1.0 |
| `bone_crack_02.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC GORE, 'MCU_Breaking Bones, Simulated Using Celery Sticks'; TDC WOOD, 'CU_Stick, Small, Breaks, X3' | CC0 1.0 |
| `bone_crack_03.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC GORE, 'MCU_Breaking Bones, Simulated Using Celery Sticks'; TDC WOOD, 'CU_Stick, Small, Breaks, X3' | CC0 1.0 |
| `bow_draw_creak.ogg` | Leather and cord stretching, generated with OpenAI Sound for this project, layered and filtered for a 450 ms draw | MIT (project licence) |
| `bow_full_draw_seat.ogg` | Soft leather contact, generated with OpenAI Sound for this project, pitched down and trimmed to 102 ms | MIT (project licence) |
| `bow_hold_strain.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC WOOD, 'CU_Ship, Creaking, Sound Design' | CC0 1.0 |
| `bow_release_single.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC SWOOSHES, 'CU_Stick, Small, Swishes, X4'; TDC METAL, 'CU_Bolt, Drop' | CC0 1.0 |
| `carthage_prepare_battle.ogg` | Composed from catalogued CC0 / Public Domain field & foley recordings (`tools/audio_field`) and `tools/audio_synth` physical synthesis | CC0 1.0 / Own work (MIT) |
| `charge_roar.ogg` | Composed from catalogued CC0 / Public Domain field & foley recordings (`tools/audio_field`) and `tools/audio_synth` physical synthesis | CC0 1.0 / Own work (MIT) |
| `dodge_roll.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC CLOTH, 'CU_Swish, Impact, Fight'; TDC FIGHT, 'CU_Bodyfall, On Grass' | CC0 1.0 |
| `elephant_charge_carthage.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC ANIMALS, 'CU_Elephant Trumpet'; TDC FOOTSTEPS, 'MCU_Running, Rocky Road' | CC0 1.0 |
| `elephant_panic.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC ANIMALS, 'CU_Elephant Trumpet' | CC0 1.0 |
| `elephant_trumpet_charge.ogg` | ElevenLabs render `Charge_of_the_War_Elephant`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `elephant_trumpet_panic.ogg` | ElevenLabs render `Distressed_War_Elephant`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `fireball_impact.ogg` | ElevenLabs render `Flame_Hit`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `gladius_shield_impacts_close.ogg` | Recorded import supplied by the project owner, generated with ElevenLabs sound effects on 2026-09-17 and converted to Vorbis; it replaces the composed CC0 cue that was here; retoned by `tools/audio_field/soften_hits.py` | Proprietary -- supplied by the project owner |
| `guard_break.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC WOOD, 'CU_Stick, Small, Breaks, X3'; TDC METAL, 'Metal, Clang, Thin 01' | CC0 1.0 |
| `guard_raise.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC CLOTH, 'CU_Swish, Impact, Fight'; TDC METAL, 'CU_Bolt, Drop' | CC0 1.0 |
| `heal_bind_wound.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC CLOTH, 'CU_Baseball Mitt, Velcro, Slow' | CC0 1.0 |
| `heal_magic_shimmer.ogg` | ElevenLabs render `Magical_Healing_Sounds`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `horse_gallop_close_pass.ogg` | Composed by `tools/audio_field/build_battle.py` from Wikimedia Commons, 'Six Horses Galloping By', Freesound Community via Pixabay | CC0 1.0 |
| `human_death_cry.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |
| `human_death_cry_v2.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |
| `human_death_cry_v3.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |
| `javelin_throw_whoosh.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC SWOOSHES, 'CU_Swishes, Big, Low'; TDC SWOOSHES, 'MCU_Cloth, Swoosh' | CC0 1.0 |
| `jump_effort.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC CLOTH, 'CU_Swish, Impact, Fight'; TDC FOOTSTEPS, 'MCU_Running, Rocky Road' | CC0 1.0 |
| `land_thud.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FIGHT, 'CU_Bodyfall, On Grass' | CC0 1.0 |
| `land_thud_v2.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FIGHT, 'CU_Bodyfall, On Grass' | CC0 1.0 |
| `lock_on_tick.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC METAL, 'CU_Small, Tin, Drop' | CC0 1.0 |
| `magic_arc_discharge.ogg` | ElevenLabs render `Magical_Voltage_Arc`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `melee_swing_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - SWOOSHES, 'SWSH-Blue Snowball Microphone, CU_Stick, Small, Swishes, X4', by Nicholas A. Judy; The Designer's Choice UCS Collection - SWOOSHES, 'SWSH-Blue Snowball Microphone, MCU_Swishes, Medium Low', by Nicholas A. Judy | CC0 1.0 |
| `melee_swing_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - SWOOSHES, 'SWSH-Blue Snowball Microphone, CU_Stick, Small, Swishes, X4', by Nicholas A. Judy; The Designer's Choice UCS Collection - SWOOSHES, 'SWSH-Blue Snowball Microphone, MCU_Swishes, Medium Low', by Nicholas A. Judy | CC0 1.0 |
| `melee_swing_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - SWOOSHES, 'SWSH-Blue Snowball Microphone, CU_Stick, Small, Swishes, X4', by Nicholas A. Judy; The Designer's Choice UCS Collection - SWOOSHES, 'SWSH-Blue Snowball Microphone, MCU_Swishes, Medium Low', by Nicholas A. Judy | CC0 1.0 |
| `melee_swing_heavy_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - SWOOSHES, 'SWSH-Blue Snowball Microphone, CU_Swishes, Big, Low', by Nicholas A. Judy | CC0 1.0 |
| `melee_swing_heavy_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - SWOOSHES, 'SWSH-Blue Snowball Microphone, CU_Swishes, Big, Low', by Nicholas A. Judy | CC0 1.0 |
| `melee_swing_heavy_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - SWOOSHES, 'SWSH-Blue Snowball Microphone, CU_Swishes, Big, Low', by Nicholas A. Judy | CC0 1.0 |
| `perfect_guard.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC METAL, 'Metal, Clang, Thin 01' | CC0 1.0 |
| `point_bite_01.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FIGHT, 'CU_Boxing Glove Hits'; TDC CLOTH, 'CU_Swish, Impact, Fight' | CC0 1.0 |
| `point_bite_02.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FIGHT, 'CU_Boxing Glove Hits'; TDC CLOTH, 'CU_Swish, Impact, Fight' | CC0 1.0 |
| `point_bite_03.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FIGHT, 'CU_Boxing Glove Hits'; TDC CLOTH, 'CU_Swish, Impact, Fight' | CC0 1.0 |
| `roman_shield_wall_impact.ogg` | Recorded import supplied by the project owner, generated with ElevenLabs sound effects on 2026-09-17 and converted to Vorbis; it replaces the composed CC0 cue that was here. | Proprietary -- supplied by the project owner |
| `roman_war_horns_orders.ogg` | Composed by `tools/audio_field/build_battle.py` from Wikimedia Commons, 'File:Hunting horn tone.ogg', by Alon-De-Lon | CC0 1.0 |
| `second_wind.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC CLOTH, 'CU_Swish, Impact, Fight'; TDC METAL, 'Metal, Clang, Thin 01' | CC0 1.0 |
| `shield_bash.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC METAL, 'Metal, Clang 01'; TDC CLOTH, 'CU_Glove Slap' | CC0 1.0 |
| `shield_bash_v2.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC METAL, 'Metal, Clang 01'; TDC CLOTH, 'CU_Glove Slap' | CC0 1.0 |
| `shield_block.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC METAL, 'Metal, Clang, Thin 01'; TDC FIGHT, 'CU_Boxing Glove Hits'; retoned by `tools/audio_field/soften_hits.py` | CC0 1.0 |
| `siege_launch.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC WOOD, 'CU_Ship, Creaking, Sound Design'; TDC SWOOSHES, 'CU_Rope, Twirling Swishes'; TDC WOOD, 'CU_Stick, Small, Breaks, X3' | CC0 1.0 |
| `soldiers_victory_cheer.ogg` | Composed from catalogued CC0 / Public Domain field & foley recordings (`tools/audio_field`) and `tools/audio_synth` physical synthesis | CC0 1.0 / Own work (MIT) |
| `spear_impact_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WOOD, 'CU_Board Drop 01'; TDC WOOD, 'CU_Board Drop 02' | CC0 1.0 |
| `spear_impact_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WOOD, 'CU_Board Drop 01'; TDC WOOD, 'CU_Board Drop 02' | CC0 1.0 |
| `spearmen_formation_advance.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FOOTSTEPS, 'MCU_Footsteps, On Grass'; TDC MUSICAL, 'CU_Drum, Snare, Military Marching Band' | CC0 1.0 |
| `stagger.ogg` | ElevenLabs render `Armored_Soldier_Stagger`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `stone_impact_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC ROCKS, 'CU_Small Stones, Kicked, X4' | CC0 1.0 |
| `stone_impact_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC ROCKS, 'CU_Small Stones, Kicked, X4' | CC0 1.0 |
| `stone_impact_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC ROCKS, 'CU_Small Stones, Kicked, X4' | CC0 1.0 |
| `sword_hit_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WEAPONS, 'CU_Sword, Hits'; retoned by `tools/audio_field/soften_hits.py` | CC0 1.0 |
| `sword_hit_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WEAPONS, 'CU_Sword, Hits'; retoned by `tools/audio_field/soften_hits.py` | CC0 1.0 |
| `sword_hit_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WEAPONS, 'CU_Sword, Hits'; retoned by `tools/audio_field/soften_hits.py` | CC0 1.0 |
| `sword_hit_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC WEAPONS, 'CU_Sword, Hits'; retoned by `tools/audio_field/soften_hits.py` | CC0 1.0 |
| `thunderbolt_cast.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `combat.thunderbolt_cast` | Own work (MIT) |
| `thunderbolt_cast_v2.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `combat.thunderbolt_cast` | Own work (MIT) |
| `thunderbolt_strike.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `combat.thunderbolt_strike` | Own work (MIT) |
| `thunderbolt_strike_v2.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `combat.thunderbolt_strike` | Own work (MIT) |
| `thunderbolt_strike_v3.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `combat.thunderbolt_strike` | Own work (MIT) |
| `vanguard_rush.ogg` | Composed from catalogued CC0 / Public Domain field & foley recordings (`tools/audio_field`) and `tools/audio_synth` physical synthesis | CC0 1.0 / Own work (MIT) |

### `sfx/economy/`

| File | Origin | Licence |
| --- | --- | --- |
| `gather_success.ogg` | ElevenLabs render `Ancient_Gathering`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `income_tick.ogg` | ElevenLabs render `Economy_Income_Tick`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `income_tick_02.ogg` | The Designer's Choice UCS Collection - OBJECTS, 'OBJCoin-Samsung Galaxy Smartphone, CU_Nickel, Drop, Spin 01', by Nicholas A. Judy | CC0 1.0 |
| `income_tick_03.ogg` | The Designer's Choice UCS Collection - OBJECTS, 'OBJCoin-Samsung Galaxy Smartphone, CU_Quarter, Drop, Spin 01', by Nicholas A. Judy | CC0 1.0 |
| `income_tick_04.ogg` | The Designer's Choice UCS Collection - OBJECTS, 'OBJCoin-Samsung Galaxy Smartphone, CU_Quarter, Drop, Spin 03', by Nicholas A. Judy | CC0 1.0 |

### `sfx/movement/`

| File | Origin | Licence |
| --- | --- | --- |
| `climb_grip_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'CU_Footsteps, Rocky Surface' | CC0 1.0 |
| `climb_grip_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'CU_Footsteps, Rocky Surface' | CC0 1.0 |
| `climb_grip_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'CU_Footsteps, Rocky Surface' | CC0 1.0 |
| `climb_grip_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'CU_Footsteps, Rocky Surface' | CC0 1.0 |
| `elephant_step_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FIGHT, 'CU_Bodyfall, On Grass' | CC0 1.0 |
| `elephant_step_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FIGHT, 'CU_Bodyfall, On Grass' | CC0 1.0 |
| `footstep_grass_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'MCU_Footsteps, On Grass' | CC0 1.0 |
| `footstep_grass_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'MCU_Footsteps, On Grass' | CC0 1.0 |
| `footstep_grass_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'MCU_Footsteps, On Grass' | CC0 1.0 |
| `footstep_grass_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'MCU_Footsteps, On Grass' | CC0 1.0 |
| `footstep_gravel_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ROCKS, 'ROCKCrsh-Samsung Galaxy Smartphone, CU_Small Stones, Kicked, X4', by Nicholas A. Judy; The Designer's Choice UCS Collection - FOOTSTEPS, 'FEETHmn-Samsung Galaxy Smartphone, CU_Footsteps, Leaves', by Nicholas A. Judy | CC0 1.0 |
| `footstep_gravel_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ROCKS, 'ROCKCrsh-Samsung Galaxy Smartphone, CU_Small Stones, Kicked, X4', by Nicholas A. Judy; The Designer's Choice UCS Collection - FOOTSTEPS, 'FEETHmn-Samsung Galaxy Smartphone, CU_Footsteps, Leaves', by Nicholas A. Judy | CC0 1.0 |
| `footstep_gravel_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ROCKS, 'ROCKCrsh-Samsung Galaxy Smartphone, CU_Small Stones, Kicked, X4', by Nicholas A. Judy; The Designer's Choice UCS Collection - FOOTSTEPS, 'FEETHmn-Samsung Galaxy Smartphone, CU_Footsteps, Leaves', by Nicholas A. Judy | CC0 1.0 |
| `footstep_gravel_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ROCKS, 'ROCKCrsh-Samsung Galaxy Smartphone, CU_Small Stones, Kicked, X4', by Nicholas A. Judy; The Designer's Choice UCS Collection - FOOTSTEPS, 'FEETHmn-Samsung Galaxy Smartphone, CU_Footsteps, Leaves', by Nicholas A. Judy | CC0 1.0 |
| `footstep_run_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'MCU_Running, Rocky Road' | CC0 1.0 |
| `footstep_run_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'MCU_Running, Rocky Road' | CC0 1.0 |
| `footstep_run_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'MCU_Running, Rocky Road' | CC0 1.0 |
| `footstep_run_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'MCU_Running, Rocky Road' | CC0 1.0 |
| `footstep_stone_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'CU_Footsteps, Rocky Surface' | CC0 1.0 |
| `footstep_stone_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'CU_Footsteps, Rocky Surface' | CC0 1.0 |
| `footstep_stone_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'CU_Footsteps, Rocky Surface' | CC0 1.0 |
| `footstep_stone_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from TDC FOOTSTEPS, 'CU_Footsteps, Rocky Surface' | CC0 1.0 |
| `footstep_stone_interior_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - FOOTSTEPS, 'FEETHmn-Samsung Galaxy Smartphone, CU_Footsteps, Rocky Surface', by Nicholas A. Judy | CC0 1.0 |
| `footstep_stone_interior_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - FOOTSTEPS, 'FEETHmn-Samsung Galaxy Smartphone, CU_Footsteps, Rocky Surface', by Nicholas A. Judy | CC0 1.0 |
| `footstep_stone_interior_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - FOOTSTEPS, 'FEETHmn-Samsung Galaxy Smartphone, CU_Footsteps, Rocky Surface', by Nicholas A. Judy | CC0 1.0 |
| `footstep_stone_interior_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - FOOTSTEPS, 'FEETHmn-Samsung Galaxy Smartphone, CU_Footsteps, Rocky Surface', by Nicholas A. Judy | CC0 1.0 |
| `hoof_earth_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'Six Horses Galloping By', Freesound Community via Pixabay | CC0 1.0 |
| `hoof_earth_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'Six Horses Galloping By', Freesound Community via Pixabay | CC0 1.0 |
| `hoof_earth_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'Six Horses Galloping By', Freesound Community via Pixabay | CC0 1.0 |
| `hoof_earth_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'Six Horses Galloping By', Freesound Community via Pixabay | CC0 1.0 |
| `hoof_earth_05.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'Six Horses Galloping By', Freesound Community via Pixabay | CC0 1.0 |
| `hoof_stone_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from ElevenLabs render `HoresForest_Path_Walk` | ElevenLabs licence held by the project author; commercial use permitted |
| `hoof_stone_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from ElevenLabs render `HoresForest_Path_Walk` | ElevenLabs licence held by the project author; commercial use permitted |
| `hoof_stone_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from ElevenLabs render `HoresForest_Path_Walk` | ElevenLabs licence held by the project author; commercial use permitted |
| `hoof_stone_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from ElevenLabs render `HoresForest_Path_Walk` | ElevenLabs licence held by the project author; commercial use permitted |
| `hoof_stone_05.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from ElevenLabs render `HoresForest_Path_Walk` | ElevenLabs licence held by the project author; commercial use permitted |
| `hooves_gallop.ogg` | ElevenLabs render `Galloping_Hooves`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `hooves_walk.ogg` | ElevenLabs render `HoresForest_Path_Walk`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |

### `sfx/orders/`

| File | Origin | Licence |
| --- | --- | --- |
| `attack_horn_stab.ogg` | ElevenLabs render `Roman_War_Horn_Blast`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `commander_rally.ogg` | ElevenLabs render `The_Commanders_Rally`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `formation_pole_shift.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC WOOD, 'CU_Floorboard, Creak'; TDC CLOTH, 'CU_Flag, Large, Flapping' | CC0 1.0 |
| `formation_pole_shift_v2.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC WOOD, 'CU_Floorboard, Creak'; TDC CLOTH, 'CU_Flag, Large, Flapping' | CC0 1.0 |
| `formation_standard_planted.ogg` | ElevenLabs render `Standard_Pole_Placement`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `gate_bolt_slide.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC DOORS, 'CU_Door Lock, Locking, Unlocking' | CC0 1.0 |
| `guard_spear_taps.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |
| `hold_shields_plant.ogg` | ElevenLabs render `Shields_Planted`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `move_kit_shuffle.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC CHAINS, 'MCU_Chains, Rattling, Rustling'; TDC FOOTSTEPS, 'CU_Footsteps, Rocky Surface'; TDC CLOTH, 'CU_Swish, Impact, Fight' | CC0 1.0 |
| `move_kit_shuffle_v2.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC CHAINS, 'MCU_Chains, Rattling, Rustling'; TDC FOOTSTEPS, 'CU_Footsteps, Rocky Surface'; TDC CLOTH, 'CU_Swish, Impact, Fight' | CC0 1.0 |
| `move_kit_shuffle_v3.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC CHAINS, 'MCU_Chains, Rattling, Rustling'; TDC FOOTSTEPS, 'CU_Footsteps, Rocky Surface'; TDC CLOTH, 'CU_Swish, Impact, Fight' | CC0 1.0 |
| `patrol_horn_two_note.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |
| `rally_banner_peg.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC CLOTH, 'CU_Flag, Large, Flapping'; TDC METAL, 'MCU_Stake, Hammer, Hit, Tent, Vampire' | CC0 1.0 |
| `run_kit_rattle.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC CHAINS, 'MCU_Chains, Rattling, Rustling'; TDC HUMAN, 'Panting, Fast' | CC0 1.0 |
| `run_kit_rattle_v2.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC CHAINS, 'MCU_Chains, Rattling, Rustling'; TDC HUMAN, 'Panting, Fast' | CC0 1.0 |
| `stop_drum.ogg` | ElevenLabs render `Damped_War_Drum_Stroke`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |

### `sfx/state/`

| File | Origin | Licence |
| --- | --- | --- |
| `commander_enter.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `state.commander_enter` | Own work (MIT) |
| `commander_exit.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `state.commander_exit` | Own work (MIT) |
| `load_complete.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `state.load_complete` | Own work (MIT) |
| `save_complete.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `state.save_complete` | Own work (MIT) |
| `speed_notch.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `state.speed_change` | Own work (MIT) |

### `sfx/ui/`

| File | Origin | Licence |
| --- | --- | --- |
| `back_cancel.ogg` | ElevenLabs render `Wooden_Box_Closure`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `click_confirm.ogg` | ElevenLabs render `Stiff_Leather_Tap`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `command_accept.ogg` | ElevenLabs render `Spear_and_Shield_Impact`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `command_refuse.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |
| `command_refuse_v2.ogg` | Synthesised with `tools/audio_synth` modal/physical primitives | Own work (MIT) |
| `confirm_seal.ogg` | ElevenLabs render `Bronze_Seal_Press`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `deselect.ogg` | ElevenLabs render `Leather_Lift_Brush`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `error_thud.ogg` | ElevenLabs render `Shield_Thud_Error`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `error_thud_v2.ogg` | ElevenLabs render `Leather_Shield_Impact`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `hover_brush.ogg` | ElevenLabs render `Fingertip_and_Parchment`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `notification.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `ui.notification` | Own work (MIT) |
| `panel_close.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `ui.panel_close` | Own work (MIT) |
| `panel_open.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `ui.panel_open` | Own work (MIT) |
| `select_group.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `ui.select_group` | Own work (MIT) |
| `select_group_v2.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `ui.select_group` | Own work (MIT) |
| `select_group_v3.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `ui.select_group` | Own work (MIT) |
| `select_unit.ogg` | ElevenLabs render `Shield_Boss_Knock`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `tab_slide.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `ui.tab_switch` | Own work (MIT) |
| `tab_slide_v2.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `ui.tab_switch` | Own work (MIT) |
| `toggle_latch.ogg` | ElevenLabs render `Toggle_Latch_UI_Click`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |

### `sfx/undead/`

| File | Origin | Licence |
| --- | --- | --- |
| `dragon_fall.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `combat.dragon_fall` | Own work (MIT) |
| `dragon_fire.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `combat.dragon_fire` | Own work (MIT) |
| `dragon_fire_v2.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `combat.dragon_fire` | Own work (MIT) |
| `dragon_inhale.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `combat.dragon_inhale` | Own work (MIT) |
| `dragon_inhale_v2.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `combat.dragon_inhale` | Own work (MIT) |
| `dragon_rouse.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `combat.dragon_rouse` | Own work (MIT) |
| `dragon_wing.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `move.dragon_wing` | Own work (MIT) |
| `dragon_wing_v2.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `move.dragon_wing` | Own work (MIT) |
| `dragon_wing_v3.ogg` | Synthesised by `tools/audio_synth/cues.py`, recipe `move.dragon_wing` | Own work (MIT) |
| `skeletons_rise.ogg` | ElevenLabs render `Rise_of_the_Ossuary`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |

### `sfx/wildlife/`

| File | Origin | Licence |
| --- | --- | --- |
| `bird_chirp.ogg` | ElevenLabs render `Morning_Bird_Chirp`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `cattle_low_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ANIMALS, 'ANMLFarm-CU_Bull Growls, Bellows, Twice, Then Snorts', by Nicholas A. Judy; radio aporee ::: maps, Piirimäe, Estonia, 'herd of cows in the early morning' | CC Public Domain Mark 1.0 |
| `cattle_low_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ANIMALS, 'ANMLFarm-CU_Bull Growls, Bellows, Twice, Then Snorts', by Nicholas A. Judy; radio aporee ::: maps, Piirimäe, Estonia, 'herd of cows in the early morning' | CC Public Domain Mark 1.0 |
| `cattle_low_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ANIMALS, 'ANMLFarm-CU_Bull Growls, Bellows, Twice, Then Snorts', by Nicholas A. Judy; radio aporee ::: maps, Piirimäe, Estonia, 'herd of cows in the early morning' | CC Public Domain Mark 1.0 |
| `cattle_low_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ANIMALS, 'ANMLFarm-CU_Bull Growls, Bellows, Twice, Then Snorts', by Nicholas A. Judy; radio aporee ::: maps, Piirimäe, Estonia, 'herd of cows in the early morning' | CC Public Domain Mark 1.0 |
| `cricket_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - AMBIENCES, 'AMBInsc-Samsung Galaxy Smartphone, CU_Crickets, Evening', by Nicholas A. Judy | CC0 1.0 |
| `cricket_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - AMBIENCES, 'AMBInsc-Samsung Galaxy Smartphone, CU_Crickets, Evening', by Nicholas A. Judy | CC0 1.0 |
| `elephant_rumble_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - HUMAN, 'HMNBrth-Blue Snowball Microphone, MCU_Thru Didgeridoo, Elephant Like', by Nicholas A. Judy; The Designer's Choice UCS Collection - ANIMALS, 'ANMLFarm-CU_Bull Growls, Bellows, Twice, Then Snorts', by Nicholas A. Judy | CC0 1.0 |
| `elephant_rumble_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - HUMAN, 'HMNBrth-Blue Snowball Microphone, MCU_Thru Didgeridoo, Elephant Like', by Nicholas A. Judy; The Designer's Choice UCS Collection - ANIMALS, 'ANMLFarm-CU_Bull Growls, Bellows, Twice, Then Snorts', by Nicholas A. Judy | CC0 1.0 |
| `elephant_rumble_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - HUMAN, 'HMNBrth-Blue Snowball Microphone, MCU_Thru Didgeridoo, Elephant Like', by Nicholas A. Judy; The Designer's Choice UCS Collection - ANIMALS, 'ANMLFarm-CU_Bull Growls, Bellows, Twice, Then Snorts', by Nicholas A. Judy | CC0 1.0 |
| `elephant_rumble_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - HUMAN, 'HMNBrth-Blue Snowball Microphone, MCU_Thru Didgeridoo, Elephant Like', by Nicholas A. Judy; The Designer's Choice UCS Collection - ANIMALS, 'ANMLFarm-CU_Bull Growls, Bellows, Twice, Then Snorts', by Nicholas A. Judy | CC0 1.0 |
| `elephant_trunk_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ANIMALS, 'ANMLFarm-CU_Bull Growls, Bellows, Twice, Then Snorts', by Nicholas A. Judy; The Designer's Choice UCS Collection - ANIMALS, 'ANMLWild-CU_Elephant Trumpet', by Nicholas A. Judy | CC0 1.0 |
| `elephant_trunk_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ANIMALS, 'ANMLFarm-CU_Bull Growls, Bellows, Twice, Then Snorts', by Nicholas A. Judy; The Designer's Choice UCS Collection - ANIMALS, 'ANMLWild-CU_Elephant Trumpet', by Nicholas A. Judy | CC0 1.0 |
| `elephant_trunk_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - ANIMALS, 'ANMLFarm-CU_Bull Growls, Bellows, Twice, Then Snorts', by Nicholas A. Judy; The Designer's Choice UCS Collection - ANIMALS, 'ANMLWild-CU_Elephant Trumpet', by Nicholas A. Judy | CC0 1.0 |
| `gull_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - BIRDS, 'BIRDSea-CU_Seagulls, Chirping, Crying, Distant Surf', by Nicholas A. Judy; radio aporee ::: maps, Rovinj, Croatia, 'seagulls and old people' | CC0 1.0 |
| `gull_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - BIRDS, 'BIRDSea-CU_Seagulls, Chirping, Crying, Distant Surf', by Nicholas A. Judy; radio aporee ::: maps, Rovinj, Croatia, 'seagulls and old people' | CC0 1.0 |
| `gull_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - BIRDS, 'BIRDSea-CU_Seagulls, Chirping, Crying, Distant Surf', by Nicholas A. Judy; radio aporee ::: maps, Rovinj, Croatia, 'seagulls and old people' | CC0 1.0 |
| `gull_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - BIRDS, 'BIRDSea-CU_Seagulls, Chirping, Crying, Distant Surf', by Nicholas A. Judy; radio aporee ::: maps, Rovinj, Croatia, 'seagulls and old people' | CC0 1.0 |
| `lamb_bleat_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'File:Sheep bleat.ogg'; Wikimedia Commons, 'File:Herd of goats bleating.ogg' | CC0 1.0 |
| `lamb_bleat_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'File:Sheep bleat.ogg'; Wikimedia Commons, 'File:Herd of goats bleating.ogg' | CC0 1.0 |
| `lamb_bleat_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'File:Sheep bleat.ogg'; Wikimedia Commons, 'File:Herd of goats bleating.ogg' | CC0 1.0 |
| `pigeon_flutter_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - WINGS, 'WINGBird-Blue Snowball Microphone, MCU_Pigeon, Flap Away, Simulated', by Nicholas A. Judy; The Designer's Choice UCS Collection - WINGS, 'WINGBird-Blue Snowball Microphone, MCU_Pigeon, Flap By, Simulated', by Nicholas A. Judy; radio aporee ::: maps, radio aporee, 'Pigeons and Others' | CC0 1.0 |
| `pigeon_flutter_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - WINGS, 'WINGBird-Blue Snowball Microphone, MCU_Pigeon, Flap Away, Simulated', by Nicholas A. Judy; The Designer's Choice UCS Collection - WINGS, 'WINGBird-Blue Snowball Microphone, MCU_Pigeon, Flap By, Simulated', by Nicholas A. Judy; radio aporee ::: maps, radio aporee, 'Pigeons and Others' | CC0 1.0 |
| `pigeon_flutter_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from The Designer's Choice UCS Collection - WINGS, 'WINGBird-Blue Snowball Microphone, MCU_Pigeon, Flap Away, Simulated', by Nicholas A. Judy; The Designer's Choice UCS Collection - WINGS, 'WINGBird-Blue Snowball Microphone, MCU_Pigeon, Flap By, Simulated', by Nicholas A. Judy; radio aporee ::: maps, radio aporee, 'Pigeons and Others' | CC0 1.0 |
| `sheep_bleat.ogg` | ElevenLabs render `Pastoral_Sheep_Bleat`, imported by `tools/audio_import/import_cues.py` | ElevenLabs licence held by the project author; commercial use permitted |
| `sheep_bleat_calm_01.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'File:Sheep bleating.ogg'; Wikimedia Commons, 'File:Corner of a sheep field in summer.ogg'; radio aporee ::: maps, Samaria Gorge, Crete, Greece, 'sheep afternoon' | Public domain |
| `sheep_bleat_calm_02.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'File:Sheep bleating.ogg'; Wikimedia Commons, 'File:Corner of a sheep field in summer.ogg'; radio aporee ::: maps, Samaria Gorge, Crete, Greece, 'sheep afternoon' | Public domain |
| `sheep_bleat_calm_03.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'File:Sheep bleating.ogg'; Wikimedia Commons, 'File:Corner of a sheep field in summer.ogg'; radio aporee ::: maps, Samaria Gorge, Crete, Greece, 'sheep afternoon' | Public domain |
| `sheep_bleat_calm_04.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'File:Sheep bleating.ogg'; Wikimedia Commons, 'File:Corner of a sheep field in summer.ogg'; radio aporee ::: maps, Samaria Gorge, Crete, Greece, 'sheep afternoon' | Public domain |
| `sheep_bleat_calm_05.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'File:Sheep bleating.ogg'; Wikimedia Commons, 'File:Corner of a sheep field in summer.ogg'; radio aporee ::: maps, Samaria Gorge, Crete, Greece, 'sheep afternoon' | Public domain |
| `sheep_bleat_calm_06.ogg` | Sliced by `tools/audio_field/build_oneshots.py` from Wikimedia Commons, 'File:Sheep bleating.ogg'; Wikimedia Commons, 'File:Corner of a sheep field in summer.ogg'; radio aporee ::: maps, Samaria Gorge, Crete, Greece, 'sheep afternoon' | Public domain |
| `wolf_bite_snap.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC FIGHT, 'CU_Smacks, Rapid'; TDC ANIMALS, 'CU_Aggresive Dog Barks and Snarls, Distant Wind Chimes' | CC0 1.0 |
| `wolf_growl_low.ogg` | Faragó et al. 2010, PLOS ONE, supporting audio S3 | CC BY 2.5 (attribution required) |
| `wolf_howl_distant.ogg` | Wikimedia Commons, `File:Wolf howls.ogg`, 13.35–17.55 s | Public domain |
| `wolf_howl_near.ogg` | Wikimedia Commons, `File:Wolf howls.ogg`, 20.05–23.65 s | Public domain |
| `wolf_pack_attack.ogg` | Faragó et al. 2010, PLOS ONE, supporting audio S3 and S2 | CC BY 2.5 (attribution required) |
| `wolf_snarl_bark.ogg` | Composed by `tools/audio_field/build_battle.py` from TDC ANIMALS, 'CU_Aggresive Dog Barks and Snarls, Distant Wind Chimes' | CC0 1.0 |

### `voices/carthage/`

| File | Origin | Licence |
| --- | --- | --- |
| `archer.ogg` | Recorded by the project author | Own work (MIT) |
| `baal_cultist.ogg` | Recorded by the project author | Own work (MIT) |
| `ballista.ogg` | Recorded by the project author | Own work (MIT) |
| `catapult.ogg` | Recorded by the project author | Own work (MIT) |
| `elephant.ogg` | Recorded by the project author | Own work (MIT) |
| `hannibal.ogg` | Recorded by the project author | Own work (MIT) |
| `hanno_the_great.ogg` | Recorded by the project author | Own work (MIT) |
| `hasdrubal_barca.ogg` | Recorded by the project author | Own work (MIT) |
| `healer.ogg` | Recorded by the project author | Own work (MIT) |
| `horse_archer.ogg` | Recorded by the project author | Own work (MIT) |
| `horse_spearman.ogg` | Recorded by the project author | Own work (MIT) |
| `horse_swordsman.ogg` | Recorded by the project author | Own work (MIT) |
| `infantry.ogg` | Recorded by the project author | Own work (MIT) |
| `numidians.ogg` | Recorded by the project author | Own work (MIT) |
| `spearman.ogg` | Recorded by the project author | Own work (MIT) |
| `swordsman.ogg` | Recorded by the project author | Own work (MIT) |

### `voices/commanders/`

| File | Origin | Licence |
| --- | --- | --- |
| `marcus_claudius_marcellus.ogg` | Recorded by the project author | Own work (MIT) |
| `publius_cornelius_scipio.ogg` | Recorded by the project author | Own work (MIT) |
| `quintus_fabius_maximus.ogg` | Recorded by the project author | Own work (MIT) |

### `voices/common/`

| File | Origin | Licence |
| --- | --- | --- |
| `builder.ogg` | Recorded by the project author | Own work (MIT) |
| `civilian.ogg` | Supplied by the project owner on 2026-09-27 as civillain.mp3 | Supplied by the project owner |

### `voices/roman/`

| File | Origin | Licence |
| --- | --- | --- |
| `archer.ogg` | Recorded by the project author | Own work (MIT) |
| `ballista.ogg` | Recorded by the project author | Own work (MIT) |
| `catapult.ogg` | Recorded by the project author | Own work (MIT) |
| `fire_legionary.ogg` | Recorded by the project author | Own work (MIT) |
| `healer.ogg` | Recorded by the project author | Own work (MIT) |
| `horse_archer.ogg` | Recorded by the project author | Own work (MIT) |
| `horse_spearman.ogg` | Recorded by the project author | Own work (MIT) |
| `horse_swordsman.ogg` | Recorded by the project author | Own work (MIT) |
| `praetorian_guard.ogg` | Recorded by the project author | Own work (MIT) |
| `spearman.ogg` | Recorded by the project author | Own work (MIT) |
| `swordsman.ogg` | Recorded by the project author | Own work (MIT) |

<!-- prettier-ignore-end -->
