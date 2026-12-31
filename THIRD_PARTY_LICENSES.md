# Third-Party Software Licenses

This document lists the licenses of third-party software used in Standard of Iron.

## Qt Framework

**License:** GNU Lesser General Public License v3 (LGPL v3)  
**Website:** https://www.qt.io  
**License Text:** https://www.gnu.org/licenses/lgpl-3.0.html  
**Source Code:** https://www.qt.io/download-open-source

### LGPL v3 Compliance

Standard of Iron complies with the LGPL v3 requirements for using Qt:

1. **Dynamic Linking**: Qt is dynamically linked to the application, not statically linked.
    - On Windows: Qt DLLs are deployed alongside the executable using `windeployqt`
    - On Linux: Qt shared libraries (.so) are linked dynamically
    - On macOS: Qt frameworks are linked dynamically

2. **No Modifications**: We do not modify Qt source code. If modifications were made, they would be released under LGPL v3.

3. **License Notice**: LGPL v3 attribution is provided in:
    - This document (THIRD_PARTY_LICENSES.md)
    - README.md (License section)
    - In-game Settings panel (About section)

4. **User Re-linking**: Users can replace the Qt libraries with their own versions because Qt is dynamically linked. This is automatic with dynamic linking - users simply replace the Qt DLLs/shared libraries in the application directory.

### Qt Components Used

- QtCore
- QtGui
- QtWidgets
- QtOpenGL
- QtQuick
- QtQml
- QtQuickControls2
- QtSql
- QtMultimedia

### Verification

To verify dynamic linking:

**Windows:**

```powershell
dumpbin /DEPENDENTS standard_of_iron.exe | findstr Qt
```

**Linux:**

```bash
ldd standard_of_iron | grep Qt
```

**macOS:**

```bash
otool -L standard_of_iron | grep Qt
```

All commands should show Qt libraries as external dependencies, confirming dynamic linking.

## Mesa 3D Windows software renderer

The Windows package includes the 64-bit `opengl32.dll` WGL loader (renamed to
`opengl32sw.dll` for Qt) and `libgallium_wgl.dll` from
[mesa-dist-win 26.1.6](https://github.com/pal1000/mesa-dist-win/releases/tag/26.1.6).
The release workflow records and verifies the upstream archive's SHA-256 before
copying either binary. `GALLIUM_DRIVER=llvmpipe` selects Mesa's CPU renderer.

Mesa's core library and llvmpipe are predominantly MIT licensed; individual
source files retain their own SPDX notices. See the
[Mesa licence index](https://docs.mesa3d.org/license.html) and
[Mesa source](https://gitlab.freedesktop.org/mesa/mesa). The Windows build and
deployment project is also MIT licensed:

> MIT License
>
> Copyright (c) 2017-2020 pal1000
>
> Permission is hereby granted, free of charge, to any person obtaining a copy
> of this software and associated documentation files (the "Software"), to deal
> in the Software without restriction, including without limitation the rights
> to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
> copies of the Software, and to permit persons to whom the Software is
> furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in all
> copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
> OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
> SOFTWARE.

## Audio Assets

Every entry in `assets/audio/audio_manifest.json` carries a `provenance` block
naming its origin and licence, and `AUDIO_LICENSES.md` is rendered from
those blocks, so the question "may we ship this" is answerable per file without
reading the prose below. The prose stays authoritative for the exact wording an
attribution needs. `scripts/audio_provenance.py --check`, which
`make audio-check` runs, fails when a track arrives without provenance, when a
shipped `.ogg` is missing from the manifest, or when the per-file list is stale.

### Synthesised cue sounds

The 14 sound effects listed with `"source": "synth"` in
`assets/audio/audio_manifest.json` are generated from the recipes in
`tools/audio_synth/` by `make audio-assets`. They are original work produced by
this repository's own code: nothing is sampled, and no third-party recording or
library is involved. No attribution or licence obligation attaches to them.

Covers the interface and state cues only. The order and build cues that used to
be synthesised here are composed from CC0 recordings now, and are listed under
the composed battle cues below. See `tools/audio_synth/README.md`.

The former synthesised combat cues are listed under composed battle cues
and generated cues below.

### Wildlife effects (`assets/audio/sfx/wildlife/`)

Four of the eight files here are cut from the recordings below.
`wolf_bite_snap.ogg` and `wolf_snarl_bark.ogg` are CC0 and listed under the
composed cues; `bird_chirp.ogg` and `sheep_bleat.ogg` are generated cues. Synthesised
versions were tried first and abandoned: measured against this repository's own
`combat/elephant_charge_carthage.ogg`, the generated growl scored **0.994
cosine similarity on its band profile** — it was, spectrally, an elephant, and
listeners heard exactly that. Real canid growls sit far lower (about 60% of
their energy below 160 Hz) and score 0.71-0.87 against the same reference.

| File                    | Origin                                                                                                                  | Licence       |
| ----------------------- | ----------------------------------------------------------------------------------------------------------------------- | ------------- |
| `wolf_howl_distant.ogg` | Wikimedia Commons, [`File:Wolf howls.ogg`](https://commons.wikimedia.org/wiki/File:Wolf_howls.ogg), seconds 13.35-17.55 | Public domain |
| `wolf_howl_near.ogg`    | the same recording, seconds 20.05-23.65                                                                                 | Public domain |
| `wolf_growl_low.ogg`    | PLOS ONE study audio S3, large-dog growl (see below)                                                                    | CC BY 2.5     |
| `wolf_pack_attack.ogg`  | the same recording layered with study audio S2, small-dog growl                                                         | CC BY 2.5     |

**Required attribution** for the two growl-derived cues:

> Growl recordings from Faragó T, Pongrácz P, Miklósi Á, Huber L, Virányi Z,
> Range F (2010), "Dogs' Expectation about Signalers' Body Size by Virtue of
> Their Growls", PLOS ONE, DOI 10.1371/journal.pone.0015175, supporting audio
> S2 and S3, used under [CC BY 2.5](https://creativecommons.org/licenses/by/2.5).
> Pitched down, trimmed, layered and loudness-normalised for this project.

`wolf_snarl_bark.ogg` used to be a third cue from this recording. It is now
composed from a CC0 dog bark instead, so two files rather than three carry the
attribution above.

A dog is _Canis lupus familiaris_ — the same species as the wolf — so its growl
is the correct sound rather than an approximation. Note that supporting audio S1
from the same paper is **Brownian noise**, a synthetic control from the
experiment, not an animal at all; check the per-file description before using
anything from a study dataset.

The wolf-howl extracts are trimmed, high-passed at 90 Hz, faded and
loudness-normalised; no other material is mixed into them. Public-domain
material carries no attribution obligation, but the source is recorded here so
the provenance of every shipped file is answerable.

### Human death cry (`assets/audio/sfx/combat/human_death_cry.ogg`)

| File                  | Origin                                                                         | Licence                |
| --------------------- | ------------------------------------------------------------------------------ | ---------------------- |
| `human_death_cry.ogg` | Internet Archive item [`male_scream`](https://archive.org/details/male_scream) | Public Domain Mark 1.0 |

Trimmed of its lead-in, high-passed at 90 Hz, faded and loudness-normalised;
nothing is mixed into it.

### Recorded combat and movement cues (`assets/audio/sfx/`)

Twenty-three short one-shots, all cut from **The Designer's Choice UCS
Collection** — original recordings by Nicholas A. Judy, released CC0 1.0 and
explicitly cleared for commercial use. Each file is a single hit or footstep
sliced out of a longer performance by `tools/audio_field/build_oneshots.py`;
`tools/audio_field/oneshots.py` records which volume, how many variants, and
the shaping applied.

| Files                                                      | Source volume and recording                                                                                                                                                                                                                                                                                                                                                |
| ---------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `combat/sword_hit_01`                                      | [WEAPONS](https://archive.org/details/Designers-Choice-Collection-Weapons), `WEAPSwrd-…CU_Sword, Hits`                                                                                                                                                                                                                                                                     |
| `combat/blade_clash_01..03`                                | the same volume, `WEAPSwrd-…Sword, Hits, Scrapes, Shings`                                                                                                                                                                                                                                                                                                                  |
| `combat/spear_impact_01..02`                               | [WOOD](https://archive.org/details/Designers-Choice-Collection-Wood), `WOODImpt-…CU_Board Drop 01` and `02`                                                                                                                                                                                                                                                                |
| `combat/arrow_impact_01`                                   | the same volume, `CU_Board Drop 03`, `04` and `05`                                                                                                                                                                                                                                                                                                                         |
| `combat/armour_hit_01..03`                                 | [METAL](https://archive.org/details/Designers-Choice-Collection-Metal), `METLImpt-…Metal, Clang/Clank, Thin`                                                                                                                                                                                                                                                               |
| `combat/stone_impact_01`                                   | [ROCKS](https://archive.org/details/Designers-Choice-Collection-Rocks), `ROCKCrsh-…CU_Small Stones, Kicked`                                                                                                                                                                                                                                                                |
| `movement/footstep_grass_01..04`                           | [FOOTSTEPS](https://archive.org/details/Designers-Choice-Collection-Footsteps), `FEETHmn-MCU_Footsteps, On Grass`                                                                                                                                                                                                                                                          |
| `movement/footstep_stone_01..04`                           | the same volume, `FEETHmn-…CU_Footsteps, Rocky Surface`                                                                                                                                                                                                                                                                                                                    |
| `movement/footstep_stone_interior_01..04`                  | the same volume, `FEETHmn-…CU_Footsteps, Rocky Surface` convolved with vaulted masonry early reflections                                                                                                                                                                                                                                                                   |
| `movement/footstep_gravel_01..04`                          | [ROCKS](https://archive.org/details/Designers-Choice-Collection-Rocks), `ROCKCrsh-…CU_Small Stones, Kicked` and `FEETHmn-…CU_Footsteps, Leaves`                                                                                                                                                                                                                            |
| `movement/footstep_run_01..04`                             | the same volume, `FEETHmn-…MCU_Running, Rocky Road`                                                                                                                                                                                                                                                                                                                        |
| `combat/melee_swing_01..03`                                | [SWOOSHES](https://archive.org/details/Designers-Choice-Collection-Swooshes), `SWSH-…CU_Stick, Small, Swishes` and `…MCU_Swishes, Medium Low`                                                                                                                                                                                                                              |
| `city/hawker_call_01..06`                                  | radio aporee ::: maps, [Berlin Zehlendorf market vendor](https://archive.org/details/aporee_66484_76873) and [Dalyan market chatter](https://archive.org/details/aporee_32850_37750) (Public Domain Mark 1.0)                                                                                                                                                              |
| `city/dog_bark_distant_01..04`                             | [ANIMALS](https://archive.org/details/Designers-Choice-Collection-Animals), `ANMLDog-…Distant_Rottweiler Puppies, Thru Window` and `…CU_Large Dog, Barking`                                                                                                                                                                                                                |
| `city/door_close_01..04`                                   | [DOORS](https://archive.org/details/Designers-Choice-Collection-Doors), `DOORWood-…Shed`, `…Close, Reverberant`, `…French Double Door`, and `DOORAntq-…Wooden Treasure Chest Close`                                                                                                                                                                                        |
| `city/cart_wheels_01..03`                                  | [VEHICLES](https://archive.org/details/Designers-Choice-Collection-Vehicles), `VEHWagn-CU_Stagecoach Pass By`                                                                                                                                                                                                                                                              |
| `city/forge_hammer_01..04`                                 | radio aporee ::: maps, [Hosingen forging stand](https://archive.org/details/aporee_14355_16708) and [Siegburg blacksmith](https://archive.org/details/aporee_26643_30744) (Public Domain Mark 1.0)                                                                                                                                                                         |
| `city/temple_bell_01..02`                                  | [BELLS](https://archive.org/details/Designers-Choice-Collection-Bells), `BELLGong-…CU_Metal, Ringing` and `BELLLrg-…CU_Rope Hung Bell`                                                                                                                                                                                                                                     |
| `city/water_splash_01..03`                                 | [WATER](https://archive.org/details/Designers-Choice-Collection-Water), `WATRSplsh-…CU_Water, Splash, Small` and `…Jump In, Splash`                                                                                                                                                                                                                                        |
| `wildlife/sheep_bleat_calm_01..06`                         | Wikimedia Commons, [`File:Sheep bleating.ogg`](https://commons.wikimedia.org/wiki/File:Sheep_bleating.ogg), [`File:Corner of a sheep field in summer.ogg`](https://commons.wikimedia.org/wiki/File:Corner_of_a_sheep_field_in_summer.ogg) (Public domain), and radio aporee ::: maps, [Samaria Gorge, Crete](https://archive.org/details/aporee_15277_17812) (PD Mark 1.0) |
| `wildlife/lamb_bleat_01..03`                               | Wikimedia Commons, [`File:Sheep bleat.ogg`](https://commons.wikimedia.org/wiki/File:Sheep_bleat.ogg) and [`File:Herd of goats bleating.ogg`](https://commons.wikimedia.org/wiki/File:Herd_of_goats_bleating.ogg) (CC0 1.0)                                                                                                                                                 |
| `wildlife/cattle_low_01..04`                               | ANIMALS, `ANMLFarm-CU_Bull Growls, Bellows` (CC0 1.0) and radio aporee ::: maps, [Piirimäe, Estonia, herd of cows](https://archive.org/details/aporee_56834_65011) (Public Domain Mark 1.0)                                                                                                                                                                                |
| `wildlife/elephant_rumble_01..04`, `elephant_trunk_01..03` | [HUMAN](https://archive.org/details/Designers-Choice-Collection-Human), `HMNBrth-…Thru Didgeridoo, Elephant Like`, and ANIMALS, `ANMLFarm-CU_Bull Growls` / `ANMLWild-CU_Elephant Trumpet`                                                                                                                                                                                 |
| `wildlife/gull_01..04`                                     | [BIRDS](https://archive.org/details/Designers-Choice-Collection-Birds), `BIRDSea-CU_Seagulls` (CC0 1.0) and radio aporee ::: maps, [Rovinj seagulls](https://archive.org/details/aporee_16431_19043) (PD Mark 1.0)                                                                                                                                                         |
| `wildlife/pigeon_flutter_01..03`                           | [WINGS](https://archive.org/details/Designers-Choice-Collection-Wings), `WINGBird-…Pigeon, Flap Away` / `Flap By` (CC0 1.0) and radio aporee ::: maps, [`Pigeons and Others`](https://archive.org/details/aporee_56822_64997) (PD Mark 1.0)                                                                                                                                |
| `wildlife/cricket_01..02`                                  | [AMBIENCES](https://archive.org/details/Designers-Choice-Collection-Ambiences), `AMBInsc-…CU_Crickets, Evening`                                                                                                                                                                                                                                                            |

CC0 requires no attribution. It is recorded here for the same reason as
everything else in this file: the provenance of every shipped sample should be
answerable.

These replaced the five-second mass-battle recordings that had been standing in
for individual impacts. Those recordings are still shipped, now bound to the
cues that actually want a whole battle — the volley, charge and ambient-state
stingers — rather than to cues that fire every ninety milliseconds.

### Recorded ambience beds (`assets/audio/ambience/`)

The looping beds are cut from recordings. The windows, gains and filtering for
the sources below are in `tools/audio_field/sources.py`. Use `make audio-field-ambience`
to rebuild them. The Colosseum crowd has a separate recipe described below.

| Bed                                             | Source                                                                                                                                                                                                                                                                                                                                                                        | Licence                               |
| ----------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------- |
| `alpine_mountain_pass`                          | radio aporee ::: maps, [Pic du Canigou, France](https://archive.org/details/aporee_65562_75723)                                                                                                                                                                                                                                                                               | Public Domain Mark 1.0                |
| `mediterranean_plains`                          | radio aporee ::: maps, [Dörflis, Naturpark Haßberge, Germany](https://archive.org/details/aporee_57775_66141), over a second window of the Canigou recording                                                                                                                                                                                                                  | Public Domain Mark 1.0                |
| `forest_ambush`                                 | radio aporee ::: maps, [Planina Razor, Tolmin, Slovenia](https://archive.org/details/aporee_57134_65382), over the wind bed below                                                                                                                                                                                                                                             | Public Domain Mark 1.0                |
| `river_crossing`                                | radio aporee ::: maps, [Joneliškės, Lithuania](https://archive.org/details/aporee_48945_55734)                                                                                                                                                                                                                                                                                | Public Domain Mark 1.0                |
| `mountain_camp_night`                           | radio aporee ::: maps, [Borsuki, Poland](https://archive.org/details/aporee_54442_62367), over the fire below                                                                                                                                                                                                                                                                 | Public Domain Mark 1.0                |
| —                                               | Wikimedia Commons, [`File:Dry grass burning in open fireplace.ogg`](https://commons.wikimedia.org/wiki/File:Dry_grass_burning_in_open_fireplace.ogg), by ezwa                                                                                                                                                                                                                 | Public domain                         |
| `storm`                                         | Own recording, Karlsruhe thunderstorm, 16 July 2026, in `tools/audio_field/recordings/`                                                                                                                                                                                                                                                                                       | Own work                              |
| `camp_fire_night`                               | Wikimedia Commons, [`File:Dry grass burning in open fireplace.ogg`](https://commons.wikimedia.org/wiki/File:Dry_grass_burning_in_open_fireplace.ogg), by ezwa                                                                                                                                                                                                                 | Public domain                         |
| `weather_rain`                                  | [The Designer's Choice UCS Collection — RAIN](https://archive.org/details/Designers-Choice-Collection-Rain), by Nicholas A. Judy                                                                                                                                                                                                                                              | CC0 1.0                               |
| `weather_snow`                                  | [The Designer's Choice UCS Collection — WIND](https://archive.org/details/Designers-Choice-Collection-Wind), by Nicholas A. Judy                                                                                                                                                                                                                                              | CC0 1.0                               |
| `battlefield_dry_wind_distant_march_01` / `_02` | radio aporee ::: maps, ['dry hillside, parched wind'](https://archive.org/details/aporee_67722_78391), under a column layered from the CC0 FOOTSTEPS volume                                                                                                                                                                                                                   | PD Mark 1.0 / CC0 1.0                 |
| `desert_army_march`                             | radio aporee ::: maps, [Cafe Tissardmine, Morocco, 'Desert Wind'](https://archive.org/details/aporee_44293_50371), plus the same column                                                                                                                                                                                                                                       | PD Mark 1.0 / CC0 1.0                 |
| `roman_road`                                    | the CC0 FOOTSTEPS volume over the dry-hillside wind                                                                                                                                                                                                                                                                                                                           | CC0 1.0 / PD Mark 1.0                 |
| `forest_ambush` (wind)                          | the same WIND collection, `WINDVege-…Thru Trees, Rustling, Faint Crickets`                                                                                                                                                                                                                                                                                                    | CC0 1.0                               |
| `roman_army_camp_01`                            | radio aporee ::: maps, [Hosingen, Luxembourg, forging stand](https://archive.org/details/aporee_14355_16708), a campfire at radio aporee ::: maps, [Rolley Lake, BC](https://archive.org/details/aporee_51228_58465) and radio aporee ::: maps, [Dalyan market chatter](https://archive.org/details/aporee_32850_37750) far back                                              | Public Domain Mark 1.0                |
| `roman_army_camp_02`                            | radio aporee ::: maps, [Siegburg, blacksmith on the medieval market](https://archive.org/details/aporee_26643_30744) over radio aporee ::: maps, [Buryanek State Recreation Area, camp fire](https://archive.org/details/aporee_57170_65434)                                                                                                                                  | Public Domain Mark 1.0                |
| `carthage_war_camp_01` / `_02`                  | radio aporee ::: maps, [Médina de Fes, Morocco](https://archive.org/details/aporee_69516_80936), over the Buryanek fire, radio aporee ::: maps, [Dartington crackling fire](https://archive.org/details/aporee_27776_32009) and radio aporee ::: maps, [the Fes marble carvers](https://archive.org/details/aporee_69606_81036)                                               | Public Domain Mark 1.0                |
| `siege_camp`                                    | radio aporee ::: maps, [Koforidua, Ghana, a hammering carpenter](https://archive.org/details/aporee_61721_71007), with the Hosingen smith and the Fes carvers                                                                                                                                                                                                                 | Public Domain Mark 1.0                |
| `burning_village_aftermath`                     | radio aporee ::: maps, [Machar landfill, refuse pile burning](https://archive.org/details/aporee_32724_37608), radio aporee ::: maps, [Tyneham, jackdaws, rooks and crows](https://archive.org/details/aporee_34467_39627), and a window of the Canigou wind                                                                                                                  | Public Domain Mark 1.0                |
| `mediterranean_harbor`                          | radio aporee ::: maps, [Rovinj, Croatia, seagulls and old people](https://archive.org/details/aporee_16431_19043), radio aporee ::: maps, [La Caletta, Italy, masts in the port](https://archive.org/details/aporee_63402_72940), radio aporee ::: maps, [Cape Clear Island, North Harbour](https://archive.org/details/aporee_50821_57980)                                   | Public Domain Mark 1.0                |
| `mediterranean_city_market`                     | the Dalyan market over the Fes medina and carvers                                                                                                                                                                                                                                                                                                                             | Public Domain Mark 1.0                |
| `city_street_day`                               | radio aporee ::: maps, [Médina de Fes, Morocco](https://archive.org/details/aporee_69516_80936), [Matera old city street](https://archive.org/details/aporee_23577_27154), and [Naples Vicolo](https://archive.org/details/aporee_54043_61909)                                                                                                                                | Public Domain Mark 1.0                |
| `city_street_night`                             | [TDC AMBIENCES](https://archive.org/details/Designers-Choice-Collection-Ambiences), `AMBInsc-…Crickets, Evening`, over radio aporee ::: maps, [Borsuki night village](https://archive.org/details/aporee_54442_62367) and Wikimedia Commons [`File:Dry grass burning in open fireplace.ogg`](https://commons.wikimedia.org/wiki/File:Dry_grass_burning_in_open_fireplace.ogg) | CC0 1.0 / PD Mark 1.0 / Public domain |
| `city_square_crowd`                             | radio aporee ::: maps, [Rome, Piazza del Popolo](https://archive.org/details/aporee_61099_70263), [Athens, Monastiraki Square](https://archive.org/details/aporee_63612_73219), and [Venice, Piazza San Marco](https://archive.org/details/aporee_46394_52794)                                                                                                                | Public Domain Mark 1.0                |
| `city_garden_day`                               | radio aporee ::: maps, [Rome, Piazza Vittorio Emanuele II park fountain & birds](https://archive.org/details/aporee_12228_14203), [Dörflis](https://archive.org/details/aporee_57775_66141), and TDC WIND, `WINDVege-…Thru Trees, Rustling`                                                                                                                                   | PD Mark 1.0 / CC0 1.0                 |
| `city_garden_dusk`                              | the Rome park fountain above with TDC AMBIENCES, `AMBInsc-…Crickets, Evening` and TDC WIND, `WINDVege-…Thru Trees`                                                                                                                                                                                                                                                            | PD Mark 1.0 / CC0 1.0                 |
| `arena_interior`                                | radio aporee ::: maps, [Nîmes, Arènes de Nîmes](https://archive.org/details/aporee_31963_36723), [Pigeons and Others](https://archive.org/details/aporee_56822_64997), and [Pic du Canigou wind](https://archive.org/details/aporee_65562_75723)                                                                                                                              | Public Domain Mark 1.0                |
| `stone_tunnel`                                  | radio aporee ::: maps, [Cagliari vaulted passage](https://archive.org/details/aporee_29527_33978), [Lisbon aqueduct interior](https://archive.org/details/aporee_44667_50809), and TDC WATER, `WATRDrip-…Cave, Water Drips`                                                                                                                                                   | PD Mark 1.0 / CC0 1.0                 |
| `livestock_market`                              | radio aporee ::: maps, [Samaria Gorge sheep](https://archive.org/details/aporee_15277_17812), [Piirimäe herd of cows](https://archive.org/details/aporee_56834_65011), and [Dalyan market chatter](https://archive.org/details/aporee_32850_37750)                                                                                                                            | Public Domain Mark 1.0                |
| `temple_precinct`                               | radio aporee ::: maps, [Istanbul courtyard](https://archive.org/details/aporee_24844_28636), Wikimedia Commons [`File:Dry grass burning in open fireplace.ogg`](https://commons.wikimedia.org/wiki/File:Dry_grass_burning_in_open_fireplace.ogg), and [Pic du Canigou wind](https://archive.org/details/aporee_65562_75723)                                                   | PD Mark 1.0 / Public domain           |
| `quay_work`                                     | radio aporee ::: maps, [La Caletta port](https://archive.org/details/aporee_63402_72940), [Cape Clear Island harbour](https://archive.org/details/aporee_50821_57980), [Rovinj seagulls](https://archive.org/details/aporee_16431_19043), and TDC WOOD, `WOODFric-…Ship, Creaking`                                                                                            | PD Mark 1.0 / CC0 1.0                 |
| `drill_field`                                   | TDC FOOTSTEPS (`FEETHmn-…On Grass`, `…Rocky Surface`) and TDC WEAPONS (`WEAPSwrd-…Scrapes, Shings`) over radio aporee ::: maps, [Hosingen smith](https://archive.org/details/aporee_14355_16708) and ['dry hillside, parched wind'](https://archive.org/details/aporee_67722_78391)                                                                                           | CC0 1.0 / PD Mark 1.0                 |

None of these licences requires attribution. They are recorded because the
provenance of every shipped file should be answerable, and because the beds are
committed rather than rendered, so nothing else in the tree says where they came
from.

Each bed is cut to a 22-second window, high-passed, shelved where the source was
too bright for a bed, loop-sealed and levelled to −19.3 LUFS. The Designer's
Choice collections are the uploader's own recordings, released for commercial
use; the aporee recordings are the contributors' own, released into the public
domain through the aporee project.

### Colosseum crowd and gates

The arena uses four [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)
field recordings from Freesound.

- D.jones's [Football Crowd – Reaction To Goal](https://freesound.org/people/D.jones/sounds/528799/)
  supplies the continuous murmur in `ambience/colosseum_crowd.ogg`.
- Philipp Feit's Millerntor Stadium recordings
  [General Ambience](https://freesound.org/people/itmightgetloud/sounds/829454/),
  [Excited](https://freesound.org/people/itmightgetloud/sounds/829453/) and
  [Chance Missed](https://freesound.org/people/itmightgetloud/sounds/829452/)
  supply the roars, applause and gasps in `sfx/arena/`.

`tools/audio_field/build_arena.py` trims, filters and changes the speed of these
recordings. It also layers the existing CC0 door and bolt sounds for the arena
gates and the project's licensed drum and horn for the challenge call.
[AUDIO_LICENSES.md](AUDIO_LICENSES.md) lists the sources for each file.

### Music (`assets/audio/music/`)

The thirty source tracks were generated for this project in August and September
2026 with **ElevenLabs**, under a licence held by the project author that permits
commercial use. The four arena loops are edits of these same recordings.

| Directory   | Tracks | Covers                                                            |
| ----------- | -----: | ----------------------------------------------------------------- |
| `menu/`     |      3 | the main theme, its alternate and the Iron Kingdom anthem         |
| `campaign/` |      2 | the campaign map                                                  |
| `base/`     |     11 | peaceful and tense beds, including two four-minute beds           |
| `events/`   |      1 | the Iron Sepulcher awakening                                      |
| `combat/`   |      7 | three neutral, two Roman, two Carthaginian                        |
| `arena/`    |      4 | Hanno, Hasdrubal, Hannibal and the Unburied                       |
| `stingers/` |      6 | victory, Carthaginian triumph, three defeats and a retreat signal |

The manifest uses `screen_context` for the frontend, `ambient_state` for the battlefield,
`faction` to favour a nation's own music and `arena_slot` for the bouts, interval and
outcomes. The arena edits use mono Vorbis at 32 kHz and quality 5.

The original imports use mono Vorbis at 32 kHz and quality 4.
`game/audio/audio_mastering.cpp` normalises music to −16.5 LUFS with up to ±6 dB of gain, capped by
`ceiling_db − peak + MAX_LIMITING_DB`, so a −1 dBTP file gets at most 4 dB of lift. A track
baked too quietly can play below the rest of the library.
`tools/audio_import/import_music.py` is the recipe that lands them there, and its `BATCHES`
table records what each import renamed each master to. The September 2026 batch
(`2026-09-iron`) added three: the `menu/` anthem, a third tense base bed and a third neutral
combat track.

#### What that means for distribution

The restriction that the previous model weights placed on the whole game is gone with those
tracks. No shipped audio now limits how the game is distributed.

The prompts and generation settings were not kept alongside the renders, so these files are
committed artefacts rather than reproducible ones — unlike the synthesised cues, there is no
recipe in the tree that regenerates them from nothing. The 48 kHz stereo FLAC masters they
were baked from are held outside the repository; the shipped files are 32 kHz mono, so a
re-bake at any other rate, or in stereo, needs those masters back.

### Generated cues (`assets/audio/sfx/`, `source: generated`)

The commander's `bow_draw_creak.ogg` and `bow_full_draw_seat.ogg` use sound
effects generated with OpenAI Sound for this project in December 2026.
The draw layers filtered leather and cord under tension. A separate, pitched-down
leather tap marks full draw. Both edits ship under the project’s MIT licence.
The field builder skips these files by default and retains the old CC0 recipes.

Forty-four one-shots were generated in August and September 2026 with **ElevenLabs**, under a licence
held by the project author that permits commercial use, replacing the synthesised cues that measured as oscillators rather
than recordings (spectral flatness 0.024 against 0.336 for the recorded material, and almost
no energy above 6 kHz). They carry `"source": "generated"` in
`assets/audio/audio_manifest.json`, alongside the existing `synth` and `field` values.

`tools/audio_import/import_cues.py` is the import recipe and the record of what became what.
It trims each render from its loudest transient outward — these arrive padded to a round
duration with the sound somewhere inside — matches the RMS of the file it replaces so the
existing mix is unchanged, ceilings at −1.9 dBFS, and encodes to 48 kHz mono Vorbis `-q:a 4`.
A plan entry can ask for `"whole"` instead of the trim, which imports the render at its
delivered length; `combat.heal` and `order.commander_rally` are both sustained pieces where
the approach and the decay are the sound, so both are imported whole.

Twenty-two files were deleted rather than replaced: surplus variants whose cue now uses one
good recording. `command.refuse_v2` also backs `combat.ability_refused`. Pausing and resuming
the game are deliberately silent and their cues are gone entirely.

Six renders predate the plan recording render names: `alerts/objective_complete`,
`build/construction_complete`, `build/construction_started` and `build/placement_rejected`
(#1366), and `combat/human_death_cry_v2` and `_v3` (#1363). `UNNAMED_IMPORTS` in the same
script records them.

### Voices (`assets/audio/voices/`)

The voice lines were **recorded by Adam Djellouli**, the project
author, and are original work created for this project. No third-party
recording, voice library, or speech-synthesis service is involved, and no
performer's rights other than the author's own attach to them.

| Directory     | Lines | Covers                                          |
| ------------- | ----: | ----------------------------------------------- |
| `roman/`      |    11 | one acknowledgement line per Roman unit type    |
| `common/`     |     2 | builder and civilian, shared by both nations    |
| `carthage/`   |    16 | the Carthaginian unit types, plus named leaders |
| `commanders/` |     3 | Marcellus, Scipio, Fabius Maximus               |

They are covered by the same MIT licence as the rest of the repository and carry
no attribution obligation or usage restriction, and place no limit on commercial
distribution.

### Composed battle cues (`assets/audio/sfx/`)

Forty-two cues — two alert horns, the mass-battle beds, two arrow layers, the
unit stingers, the shield, guard, bow, movement and siege sets, the wolf cues
and `heal_bind_wound` — were **generated by an earlier model and have been replaced
with CC0 material**. They were the second half
of a licence restriction that no longer applies to anything shipped; the music
that was the other half has since been replaced too.

They are composed rather than extracted: a Punic-war battlefield is not
something anyone holds a field recording of, so each cue is a stack of CC0
recordings summed together, offset, filtered and enveloped.
`tools/audio_field/battle.py` is the recipe — which recordings, which windows,
what shaping — and `tools/audio_field/build_battle.py` renders it.

| Cues                                                                                                                                                                                                                 | Built from                                                                                                                                                                                                                                                                                                                                                                                                       |
| -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `alerts/enemy_spotted_horn`, `alerts/reinforcements_arrived`, `roman_war_horns_orders`, the horn layer of `carthage_prepare_battle`                                                                                  | Wikimedia Commons, [`File:Hunting horn tone.ogg`](https://commons.wikimedia.org/wiki/File:Hunting_horn_tone.ogg) — one real brass note played at 0.70× into the cornu register, or 0.62× for Carthage so the two armies do not answer in the same voice                                                                                                                                                          |
| `battlefield_crowd_chaos`, `_distant_mass_01`, `aftermath_battlefield`, `army_retreat_panic`, `soldiers_victory_cheer`, `carthage_prepare_battle`                                                                    | CROWDS, `CRWDApls-…Crowd Applause, Cheering, Yelling, Whooping`, high-passed off the applause and lowpassed for distance                                                                                                                                                                                                                                                                                         |
| `army_march_dirt_mass`, `spearmen_formation_advance`                                                                                                                                                                 | FOOTSTEPS, `FEETHmn-…Running, Rocky Road` and `…On Grass`, summed against themselves at offsets sharing no common factor; MUSICAL, `MUSCPerc-…Drum, Snare, Military Marching Band`                                                                                                                                                                                                                               |
| `arrows_many_overhead`, `arrows_overhead_dark`, `javelin_throw_whoosh`                                                                                                                                               | SWOOSHES, `SWSH-…Swishes, Big, Low`, `…Medium Low`, `…Stick, Small, Swishes, X4`, `…Cloth, Swoosh`, `WHSH-…Fly By, Short`                                                                                                                                                                                                                                                                                        |
| `roman_shield_wall_impact`, `gladius_shield_impacts_close`                                                                                                                                                           | FIGHT, `FGHTImpt-…Boxing Glove Hits`, `…Smacks, Rapid`, `FGHTBf-…Bodyfall, On Grass`; METAL, `METLImpt-…Metal, Clang, Thin 01` and `…Clang, Dull, Quiet`                                                                                                                                                                                                                                                         |
| `horse_gallop_close_pass`                                                                                                                                                                                            | Wikimedia Commons, [`File:Six Horses Galloping By.ogg`](https://commons.wikimedia.org/wiki/File:Six_Horses_Galloping_By.ogg) — one real pass, taken at the moment the horses draw level (see below)                                                                                                                                                                                                              |
| `elephant_charge_carthage`, `elephant_panic`                                                                                                                                                                         | ANIMALS, `ANMLWild-CU_Elephant Trumpet`                                                                                                                                                                                                                                                                                                                                                                          |
| `wolf_bite_snap`                                                                                                                                                                                                     | FIGHT, `FGHTImpt-…Smacks, Rapid` for the wet impact, under ANIMALS, `ANMLDog-…Aggresive Dog Barks and Snarls, Distant Wind Chimes` for the animal on top of it                                                                                                                                                                                                                                                   |
| `wolf_snarl_bark`                                                                                                                                                                                                    | ANIMALS, `ANMLDog-…Aggresive Dog Barks and Snarls, Distant Wind Chimes`, one isolated bark — the same species reasoning the other wildlife cues use                                                                                                                                                                                                                                                              |
| `charge_roar`, `vanguard_rush`                                                                                                                                                                                       | CROWDS, the same applause recording high-passed off its claps, over FOOTSTEPS, `FEETHmn-…Running, Rocky Road` ranked at incommensurate offsets so a shout has a column behind it                                                                                                                                                                                                                                 |
| `siege_launch`                                                                                                                                                                                                       | WOOD, `WOODFric-…Ship, Creaking` and `WOODBrk-…Stick, Small, Breaks`; SWOOSHES, `SWSH-…Rope, Twirling` for the arm                                                                                                                                                                                                                                                                                               |
| `shield_bash`, `shield_block`, `guard_break`, `guard_raise`, `perfect_guard`                                                                                                                                         | METAL, `METLImpt-…Metal, Clang 01` and `…Clang, Thin 01`; CLOTH, `CLOTHImpt-…Glove Slap` and `…Swish, Impact, Fight`; WOOD, `WOODBrk-…Stick, Small, Breaks` for the guard failing; FIGHT, `FGHTImpt-…Boxing Glove Hits`                                                                                                                                                                                          |
| `blade_bite`, `point_bite`, `bone_crack`, `body_blow`                                                                                                                                                                | FIGHT, `FGHTImpt-…Boxing Glove Hits` for the weight; GORE, `GOREBone-…Breaking Bones, Flesh Crunching`, `…Simulated Using Celery Sticks` and `…Neck, Snap`                                                                                                                                                                                                                                                       |
| `bow_hold_strain`, `bow_release_single`                                                                                                                                                                              | WOOD, `WOODFric-…Ship, Creaking` for sustained strain, SWOOSHES, `SWSH-…Stick, Small, Swishes` and METAL, `METLImpt-…Bolt, Drop` for release                                                                                                                                                                                                                                                                     |
| `dodge_roll`, `jump_effort`, `land_thud`                                                                                                                                                                             | CLOTH, `CLOTHImpt-…Swish, Impact, Fight`; FIGHT, `FGHTBf-…Bodyfall, On Grass`; FOOTSTEPS, `FEETHmn-…Running, Rocky Road`                                                                                                                                                                                                                                                                                         |
| the order and build acknowledgements (`orders/move_kit_shuffle`, `run_kit_rattle`, `formation_pole_shift`, `gate_bolt_slide`, `rally_banner_peg`; `build/placement_begin`, `unit_queued`, `gate_open`, `gate_close`) | CHAINS, `CHAINMvmt-…Chains, Rattling, Rustling` for mail; FOOTSTEPS, `FEETHmn-…Footsteps, Rocky Surface`; HUMAN, `HMNBrth-…Panting, Fast`; CLOTH, `CLOTHFlp-…Flag, Large, Flapping`; DOORS, `DOORHdwr-…Door Lock`, `DOORCreak-…Two, Long`, `DOORWood-…Shed, Open, Close`; METAL, `METLImpt-…Stake, Hammer, Hit, Tent`; WOOD, `WOODImpt-…Board Drop 03`; PAPER, `PAPRImpt-…Paper, Punch, Rip` and `PAPRRip-…Card` |
| `second_wind`, `heal_bind_wound`, `lock_on_tick`, `ability_refused`                                                                                                                                                  | CLOTH, `CLOTHRip-…Baseball Mitt, Velcro, Slow` for linen being bound; METAL, `METLImpt-…Small, Tin, Drop` and `…Metal, Clang, Dull, Quiet`                                                                                                                                                                                                                                                                       |

Every source above except the horses is from **The Designer's Choice UCS
Collection**, original recordings by Nicholas A. Judy, released **CC0 1.0** and
explicitly cleared for commercial use — the same collection the sword hits and
footsteps already come from.

The horns come from **Wikimedia Commons,
[`File:Hunting horn tone.ogg`](https://commons.wikimedia.org/wiki/File:Hunting_horn_tone.ogg)**,
by Alon-De-Lon, released **CC0 1.0** — one real brass horn, first note only,
played at 0.70× so its 185 Hz fundamental lands at 130 Hz. The Designer's Choice
collection does hold a genuine war horn (HORNS, `HORNTrad-…CU_Viking War`) and it
was used here first, but it is a phone recording carrying 25–48 dB more energy
above 1.2 kHz than below 300 Hz, which reads as rattle rather than as a horn.
Nothing shipped draws on it any more — `carthage_prepare_battle` was the last
cue holding it and was rebuilt on the brass note too. A transposed didgeridoo was tried in between and rejected for the opposite
reason: it has the low end, but its buzz puts a bright band at 1.6–4 kHz that
reads as metallic. Measured on the shipped files the brass note runs 23–29 dB
_down_ in that band.

The cavalry cue comes from **Wikimedia Commons,
[`File:Six Horses Galloping By.ogg`](https://commons.wikimedia.org/wiki/File:Six_Horses_Galloping_By.ogg)**,
by the Freesound Community via Pixabay, released **CC0 1.0**. That collection has
no real horse in it: its `FOOTSTEPS/HORSE` folder is coconut shells and a
simulated wood floor, which is what the cavalry cues were first built from and why
they sounded like a pantomime rather than cavalry. The recording is one pass — six
horses closing, drawing level and running on — and the close pass takes the moment
they are level, with the real Doppler already in the material.

CC0 requires no attribution; all of it is recorded here because the provenance of
every shipped file should be answerable.

Two things were fixed in passing, because the replacements had to be measured
against the originals anyway:

- **28 of the 32 originals decoded over 0 dBFS**, by up to +2.33 dB. They were
  mastered to full scale and Vorbis is lossy, so they clipped on playback. Every
  rebuilt cue is ceilinged at −1.9 dBFS.
- **The alert cues were all exactly 10.0 seconds and the combat cues exactly
  5.0**, which was the generator's default length rather than a decision about
  how long a horn should sound. They are now as long as they need to be, up to
  8 s for the aftermath bed.

Effect cues are deliberately not loudness-normalised at runtime — the level in
the file is the design decision (see `docs/AUDIO_SYSTEM.md`). Each
replacement is therefore matched to the RMS of the file it replaces, so the mix
is unchanged.

The manifest records a `source` tag for each effect under `assets/audio/sfx/`.
It uses `synth` for synthesised cues, `generated` for ElevenLabs and OpenAI
renders, `field` for cues cut or composed from recordings and `recorded` for
imports supplied by the project owner.

### Where the audio actually ships

`assets/audio/sfx` and `assets/audio/voices` are redistributed inside the binary
via `assets.qrc`. Music and the ambience beds are not embedded, but they are
installed alongside the binary and redistributed just the same.

## 3D Models

The horse and elephant bodies are the only third-party meshes in the game.
Both are low-poly skinned models released **CC0 1.0**, compiled by the project
into `assets/creatures/horse/horse.cmesh` and
`assets/creatures/elephant/elephant.cmesh`. Geometry, skin weights, rig and
animation clips all come from the originals; the project's own changes are the
rescaling, the material split into palette roles, and, for the elephant, a
mirrored second eye and new eye discs (`tools/mesh_preview/build_elephant_asset.sh`).

| Creature | Source                                                                                                                                                                    | Licence |
| -------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------- |
| Horse    | **Quaternius**, [Ultimate Animated Animal Pack](https://quaternius.com/packs/ultimateanimatedanimals.html) — the `Horse` model, its `AnimalArmature` rig and all 13 clips | CC0 1.0 |
| Elephant | **syncopika**, [low poly elephant model](https://opengameart.org/content/low-poly-elephant-model) on OpenGameArt (2018) — mesh, rig and its five clips                    | CC0 1.0 |

CC0 requires no attribution. The sources are recorded because the compiled
packages carry no trace of them: the compiler rewrites the glTF `asset` block
and renames every mesh and material, so the clip and bone names are the only
fingerprint left.

## Bundled Libraries

Four libraries are vendored under `third_party/` and compiled directly into
the game binary, so their terms travel with every release package.

| Library                                                | Version               | Licence                                                | Used for                                   |
| ------------------------------------------------------ | --------------------- | ------------------------------------------------------ | ------------------------------------------ |
| [miniaudio](https://github.com/mackron/miniaudio)      | v0.11.23 (2025-09-11) | Public domain (Unlicense) **or** MIT-0, at your option | audio device output and mixing             |
| [stb_vorbis](https://github.com/nothings/stb)          | v1.22                 | Public domain (Unlicense) **or** MIT, at your option   | Ogg Vorbis decoding                        |
| [Zstandard](https://github.com/facebook/zstd)          | 1.5.7                 | BSD 3-Clause **or** GPLv2, at your option              | baked creature cache compression           |
| [meshoptimizer](https://github.com/zeux/meshoptimizer) | 0.22                  | MIT                                                    | simplified small-on-screen creature meshes |

**This project takes the public-domain option for both.** Neither library then
requires attribution or a licence notice in the binary. They are recorded here
for the same reason as everything else in this file: what ships should be
answerable. If a downstream redistributor prefers the MIT option instead, the
full licence text sits at the bottom of each vendored header.

None of the four is modified. All are permissive enough to impose no
restriction on commercial use, and no shipped asset restricts it either.

**Zstandard is used under its BSD licence**, which does require its notice to
travel with binary redistributions. This file ships in every package, so the
notice lives here:

```text
BSD License

For Zstandard software

Copyright (c) Meta Platforms, Inc. and affiliates. All rights reserved.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

 * Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

 * Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

 * Neither the name Facebook, nor Meta, nor the names of its contributors may
   be used to endorse or promote products derived from this software without
   specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

**meshoptimizer is used under its MIT licence**, whose notice must accompany
copies of the software, so it lives here too:

```text
MIT License

Copyright (c) 2016-2024 Arseny Kapoulkine

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Bundled Fonts

Typography ships in `assets/fonts/` rather than being requested from the host,
so that the game and its promotional captures letter identically on every
machine. Files there are redistributed inside the game package.

| Font                  | Licence | Copyright                                                       | Used for                                     |
| --------------------- | ------- | --------------------------------------------------------------- | -------------------------------------------- |
| EB Garamond 12 Bold   | OFL-1.1 | 2010–2012 Georg Duffner, http://www.georgduffner.at/ebgaramond/ | body serif, caption fallback, glyph coverage |
| Standard Iron Display | OFL-1.1 | 2026 Standard of Iron contributors                              | titles, headings, big numbers, reel captions |

The OFL-1.1 text for EB Garamond travels with the file as
`assets/fonts/OFL-EBGaramond.txt`, as that licence requires. Standard Iron
Display is original to this project and released under the same licence so it
can be redistributed on the same terms as everything it sits beside; its text
is at `assets/fonts/OFL-StandardIronDisplay.txt`.

Neither font restricts commercial use.
