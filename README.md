# Standard of Iron

Command Rome or Carthage in a free, open-source real-time strategy game set during the Second Punic War. In single-player, order a cavalry charge from above, then press **Enter** to fight alongside your troops. They’ll keep following your orders.

[Download the latest release](https://github.com/djeada/Standard-of-Iron/releases/latest) or [play the free Steam demo](https://store.steampowered.com/app/5345900/Standard_of_Iron_Demo/). The demo includes the whole game as it stands, from Hannibal’s campaign to LAN skirmishes you can host yourself.

[Trailer](https://www.youtube.com/watch?v=Yp4H5qeMjlE) · [Play a challenge or contribute](docs/COMMUNITY.md) · [Make a mod](docs/MODS.md) · [Build](#building-from-source) · [How the engine works](docs/ARCHITECTURE.md)

![Carthaginian war elephants carry archers above the infantry as the two armies meet in a mountain valley](docs/screenshots/battle.webp)

## Your first battle

Choose **Tutorial** from the [main menu](docs/screenshots/main-menu.webp) or start a skirmish. Drag to select troops, right-click to move or attack, and press **V** to choose a [formation](docs/FORMATION_ARCHITECTURE.md#battle-orders).

You can change the interface under **Settings → System & Saves → Language**. Choose English, French, Italian, German, Spanish (Spain), Arabic, Polish, Brazilian Portuguese, Russian or Turkish. Voices stay in English. To try a language for one session, launch the game with `--language fr` or `--language it`.

Under arrow fire, select your swordsmen, press **G** and click the ground. Once the shields lock, right-click ahead to march under cover. Press **G** again to open ranks and fight at full strength.

|                                             Rome · Testudo                                             |                                                    Carthage · Shield wall                                                    |
| :----------------------------------------------------------------------------------------------------: | :--------------------------------------------------------------------------------------------------------------------------: |
| ![Legionaries fold their shields into a roof and advance under a volley](docs/screenshots/testudo.gif) | ![Carthaginian swordsmen bring their round shields forward and advance in staggered ranks](docs/screenshots/shield-wall.gif) |
|                             The roof catches arrows from every direction.                              |                                       The wall moves faster. Keep it facing the enemy.                                       |

Before the enemy cavalry charges, select your spearmen and press **Ctrl+1** to store them in group 1. After selecting other troops, press **1** to get the spearmen back, or press **1** twice quickly to centre the camera on them as well. When you see the riders coming, press **H** to hold. The first rank stops the riders. Send your own cavalry around the flank while the enemy archers are exposed.

## Fight as the commander

Press **Enter** to take control, then **T** to lock onto an enemy. A gold diamond means they’re in reach. With a sword, land two left-click attacks, then middle-click to [finish the combo](docs/COMBAT_SYSTEM.md#the-commander-in-person). Right-click to guard or press **Enter** to return to your army.

<p align="center">
  <img src="docs/screenshots/commander-duel.gif" alt="Scipio trades sword and shield blows with Hannibal in front of the Roman line">
</p>

In [The Barcid Road](docs/BARCID_SCENARIOS.md), you lead Hannibal through eight battles. At the Rhône, you can push across the pontoon, send rafts south or wait for reinforcements to appear behind the guards.

|                                                   The Barcid Road                                                    |                                              Crossing the Alps                                               |
| :------------------------------------------------------------------------------------------------------------------: | :----------------------------------------------------------------------------------------------------------: |
| ![Hannibal’s route into Italy with the next mission selected on the campaign map](docs/screenshots/barcid-road.webp) | ![Elephants and infantry approach a timber fort on a snowy mountain pass](docs/screenshots/alpine-pass.webp) |

For a fight against the dead, try [Iron Sepulcher Watch](docs/WORLD_AND_MISSIONS.md#iron-sepulcher-watch). Lead Fabius to Barrow Field, survive two risings and purify the shrine.

![Fabius leads a Roman patrol through the snow toward a firelit outpost at night](docs/screenshots/iron-sepulcher.webp)

## Walking the city

|                                          Rome · Hannibal ad Portas                                           |                                              Carthage · Hannibal Comes Home                                               |
| :----------------------------------------------------------------------------------------------------------: | :-----------------------------------------------------------------------------------------------------------------------: |
| ![Legionaries gather between the temples and colonnades of the Roman Forum](docs/screenshots/city-walk.webp) | ![The circular harbour and its island lighthouse sit below the walls of Carthage](docs/screenshots/carthage-harbour.webp) |

Open **Missions** and start **Hannibal ad Portas** to defend Rome or **Hannibal Comes Home** to defend Carthage. Press **Enter** to take control, walk with **WASD** and hold **Shift** to run. Press **J** beside a horse at a stable, or beside one of your own elephants, to ride it. Watch the compass for district names and the diamond that points to your nearest market.

Walk up to your market’s counter, press **Tab** and choose **Merchant**. Lucius and Hanno each sell a different sword, spear and bow. Purchases use your army’s gold. Switch to **Equipment** to put a weapon in your hand.

Fight enemy troops in person to earn XP. Your first 40 XP earn a skill point. Open **Tab → Skills** to train in close combat, shield drill or archery and unlock the next technique in that branch. Training stays in your save and carries forward after a campaign victory. A new skirmish starts at level one.

## Building a settlement

For a peaceful settlement, choose **Skirmish** and tick **Economy only**. Pick a base and build, farm and trade for as long as you like. There are no opponents or victory conditions.

![Builders work on new foundations while the player recruits troops at the barracks](docs/screenshots/settlement.webp)

If your barracks run out of recruits, check the farms. Builders harvest grain, households spend food to raise civilians, and those civilians walk to the barracks to join the reserve.

Build barracks near the woods to shorten the trip for your woodcutters. As Carthage, build your market beside your farms. Each farm within 40 metres adds [five gold per minute](docs/ECONOMY.md#markets-gates-and-gold) to the market’s income.

## Multiplayer and replays

You can play a skirmish for free on your local network (LAN). Everyone needs the same build, operating system and maps.

Choose **Multiplayer** on each computer. One player hosts the skirmish and the others enter the host’s local IP address to join. The default port is TCP `47624`. Pick a base and mark yourself **Ready**. **Shift+Enter** opens chat with everyone, including opponents.

Network matches disable direct commander control, saves and replays. To replay a single-player battle, enable **Record match** before you start and open **Replays** afterwards.

After enabling **Record match**, tick **Include camera and selection** before starting to save your camera movements, selections and pointer in a separate file alongside the match. In **Replays**, look for the **Camera track** label. During playback, use **Follow recorded view** to see the saved view or **Free camera** to move the camera yourself.

## How the engine works

Right-click a clearing with three units selected. The game records a single destination. By the time the troops arrive, another company may have taken the best ground. How do the units find room, and how can a replay put them in the same places?

[Follow a move order through the engine](docs/ARCHITECTURE.md) from the Qt Quick interface to the C++20 simulation. The game advances in fixed steps of 1/60 second. Each unit has a 64-bit entity handle, so an order for a fallen unit can’t accidentally reach its replacement.

For a closer look, see how [the AI decides to cross a river](docs/AI_ARCHITECTURE.md), how [spearmen stop a charge](docs/COMBAT_SYSTEM.md) or how [the renderer keeps a rider in the saddle](docs/RENDERING_ARCHITECTURE.md).

## Building from source

The game runs on 64-bit Linux, macOS and Windows. You’ll need CMake 3.21 or newer, C and C++20 compilers, Python 3, OpenGL development files for a 3.3 Core context and [Qt 6.4 or newer](cmake/QtSetup.cmake) with Core, Network, Widgets, OpenGL, OpenGL Widgets, Quick, QML, Quick Controls 2 and SQL.

On Linux or macOS, start in a terminal. On Windows, see the [MSVC and Ninja build](.github/workflows/build-windows.yml).

```sh
git clone https://github.com/djeada/Standard-of-Iron.git
cd Standard-of-Iron
make check-deps
```

If you need packages, `make install` runs the [dependency installer](scripts/setup-deps.sh) with apt, pacman, dnf or Homebrew. Once the dependencies are ready, run `make build-app`.

On Linux, launch `./build/bin/standard_of_iron`. On macOS, use `open build/bin/standard_of_iron.app`.

For everyday builds, `make build-app`, `make build` and `make test` keep C++ optimizations and skip link-time optimization (LTO) on GCC and Clang. On Linux they try mold or lld for faster linking. The game loads embedded QML at startup, which saves compiling a C++ file per QML component but can slow the first launch. To precompile QML, use `make build-app CMAKE_ARGS=-DSOI_PRECOMPILE_QML=ON`.

`make release` and fresh direct CMake builds enable LTO and QML precompilation by default. Switching LTO on or off recompiles the tree. Use `make release BUILD_DIR=build-release` to keep both builds.

For quick edits, run `make build-fast` and launch the game from `build-fast/bin/`. This builds only the game and its assets, with line numbers for backtraces. It skips GoogleTest, leaves QML compilation to startup and tries mold or lld on Linux. The first launch can take longer. Use `make build-app` for the optimized game.

Fresh development builds use Ninja and ccache when available. Existing build directories keep their generator and compiler launcher. The first configuration fetches GoogleTest by default. The campaign map ships with the source. If the [map pipeline](scripts/run-map-pipeline.sh) detects missing or older outputs, it may download data to rebuild them.

On Linux, `make run` rebuilds and launches the game. It also [backs up the save database and removes slots](scripts/purge-stale-saves.py) whose source maps are newer than their saves. Launch the binary directly to skip that cleanup. For graphics troubleshooting, pass `--force-software` to use the CPU renderer.

Run `make editor` to [make a skirmish map](docs/MAP_EDITOR.md) or `make arena` to inspect a scene from any angle. The [Arena](tools/arena/README.md) scenarios `testudo_advance`, `shield_wall_advance` and `promo_commander_duel` show the moves pictured above.

See [Contributing](CONTRIBUTING.md) for development builds and [Testing](tests/README.md) for running one suite or the full set with `make test`.

The code is [MIT licensed](LICENSE). See the [third-party and asset licences](THIRD_PARTY_LICENSES.md) and [audio credits](AUDIO_LICENSES.md) for reuse terms.
