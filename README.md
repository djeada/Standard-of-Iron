# Standard of Iron

![Infantry clash in the centre as cavalry ride around the flanks in a 2,000-soldier battle](docs/screenshots/battle.webp)

Standard of Iron is an open-source real-time strategy game set during the Second Punic War. Lead Rome or Carthage. In single-player, order a cavalry charge from above, then press **Enter** to join the fight as your commander. Your troops keep following your orders.

[Download](https://github.com/djeada/Standard-of-Iron/releases) · [Steam demo](https://store.steampowered.com/app/5345900/Standard_of_Iron_Demo/) · [Trailer](https://www.youtube.com/watch?v=Yp4H5qeMjlE) · [Build](#building-from-source)

## Your first battle

Choose **Tutorial** from the [main menu](docs/screenshots/main-menu.webp) or start a skirmish. Drag to select troops, right-click to move or attack, and press **V** to choose a [formation](docs/FORMATION_ARCHITECTURE.md#battle-orders).

When you see cavalry coming, select your spearmen and press **H** to hold. The first rank stops the riders. Send your own cavalry around the flank while the enemy archers are exposed.

On foot, use **T** to lock onto an enemy. A gold diamond means they’re in reach. With a sword, land two left-click attacks, then middle-click to [finish the combo](docs/COMBAT_SYSTEM.md#the-commander-in-person). Right-click to guard or press **Enter** to return to your army.

In [The Barcid Road](docs/BARCID_SCENARIOS.md), you lead Hannibal through eight battles. At the Rhône, you can push across the pontoon, send rafts south or wait for reinforcements to appear behind the guards.

## Walking the city

Start a single-player skirmish on **Rome** or **Carthage** from the city side. Press **Enter** to take control, walk with **WASD** and hold **Shift** to run. Watch the compass for district names and the diamond that points to your nearest market.

Within six metres of your market, press **Tab** and choose **Merchant**. Lucius and Hanno each sell a different sword, spear and bow. Purchases use your army’s gold. Switch to **Equipment** to put a weapon in your hand.

Fight enemy troops in person to earn XP. Your first 40 XP earn a skill point. Open **Tab → Skills** to train in close combat, shield drill or archery and unlock the next technique in that branch. Training stays in your save and carries forward after a campaign victory. A new skirmish starts at level one.

## Building a settlement

![Villagers walk between the houses and the market](docs/screenshots/village.webp)

For a peaceful settlement, choose **Skirmish** and tick **Economy only**. Pick a base and build, farm and trade for as long as you like. There are no opponents or victory conditions.

If your barracks run out of recruits, check the farms. Builders harvest grain, households spend food to raise civilians, and those civilians walk to the barracks to join the reserve.

Build barracks near the woods to shorten the trip for your woodcutters. As Carthage, build your market beside your farms. Each nearby farm earns you [extra gold](docs/ECONOMY.md).

## Multiplayer and replays

Choose **Multiplayer** to host a skirmish or join by address. You’ll need the same build, operating system and maps. The default port is TCP `47624`. Pick a base and mark yourself **Ready**. **Shift+Enter** opens chat with everyone, including opponents.

Network matches disable direct commander control, saves and replays. To replay a single-player battle, enable **Record match** before you start and open **Replays** afterwards.

## Building from source

The game runs on 64-bit Linux, macOS and Windows with OpenGL 3.3 Core. For graphics troubleshooting, `--force-software` selects the lower-fidelity CPU renderer.

You’ll need CMake 3.21+, a C++20 compiler, Qt 6.4+ (Widgets, Network, Quick, QML, Quick Controls 2, SQL and OpenGL), OpenGL development files, Python 3 and FFmpeg with Vorbis support. The first build may download campaign map data.

On Debian, Ubuntu, Arch, Manjaro or macOS with Homebrew, `make install` installs the dependencies. Skip it if you already have them. On Windows, follow the [MSVC and Ninja build](.github/workflows/build-windows.yml).

```sh
git clone https://github.com/djeada/Standard-of-Iron.git
cd Standard-of-Iron
make install
make run
```

Run `make editor` for the map editor or `make test` for the [test suite](tests/README.md).

We recorded the clips above in the game’s [Arena](tools/arena/README.md). Run `make arena` and choose `massed_battle_1000` or `village_day_life` to try them yourself.

[Contributing](CONTRIBUTING.md) · [Architecture](docs/ARCHITECTURE.md) · [Rendering](docs/RENDERING_ARCHITECTURE.md) · [Pathfinding](docs/PATHFINDING_ARCHITECTURE.md) · [AI](docs/AI_ARCHITECTURE.md) · [Missions](docs/WORLD_AND_MISSIONS.md) · [Interface](docs/UI_DESIGN_SYSTEM.md) · [Audio](docs/AUDIO_SYSTEM.md)

The code is [MIT licensed](LICENSE). See the [third-party and asset licences](THIRD_PARTY_LICENSES.md) and [audio credits](AUDIO_LICENSES.md) for reuse terms.
