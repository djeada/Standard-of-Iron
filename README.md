# Standard of Iron

<img src="docs/screenshots/rome.gif" width="100%" alt="A Roman settlement by day and night, from the forum rooftops to the troops in the streets">

Standard of Iron is an open-source real-time strategy game about Rome and Carthage in the Second Punic War. Send your spearmen to hold a bridge, then press **Enter** to fight beside them. The rest of your army keeps following your orders.

[Download a release](https://github.com/djeada/Standard-of-Iron/releases) · [Try the Steam demo](https://store.steampowered.com/app/5345900/Standard_of_Iron_Demo/) · [Watch the trailer](https://www.youtube.com/watch?v=Yp4H5qeMjlE) · [Build from source](#building-from-source)

## Your first battle

From the [main menu](docs/screenshots/main-menu.webp), choose **Tutorial** for a guided battle or **Play Skirmish** to pick a map and an opponent. Drag to select troops and right-click to move or attack. When cavalry charges, select your spearmen and press **H** to hold. The riders stop at the first rank.

In **Campaign**, you lead Hannibal through eight missions on [The Barcid Road](docs/BARCID_SCENARIOS.md). At the Rhône, do you rush the bridge or wait for Hanno’s men to attack from behind? By Zama, you’re fighting both the Romans and the dead of the Iron Sepulcher.

## Formations

Press **V** with troops selected to plan a formation. These diagrams show two [battle orders](docs/FORMATION_ARCHITECTURE.md#battle-orders), with Rome in red and Carthage in blue.

<p>
  <img src="docs/screenshots/cannae.gif" width="49%" alt="Cannae. Carthage’s centre retreats and its wings turn in on the advancing Romans.">
  <img src="docs/screenshots/zama.gif" width="49%" alt="Zama. Roman troops open lanes for the charging elephants.">
</p>

At **Cannae**, Carthage’s centre gives ground. The farther the Romans follow, the deeper they march into the pocket. Then both wings turn in.

At **Zama**, Rome’s second line steps sideways behind the first. The gaps become lanes wide enough for charging elephants to run through without trampling anyone.

## Fighting as your commander

![The sword combo bar after successive hits. A second cut opens a sweep or a finisher.](docs/screenshots/sword-combo.gif)

Try landing two sword cuts with the left mouse button. Middle-click to finish, or left-click again to sweep through nearby enemies. A miss or a block breaks the chain. The diamonds count hits and the bar shows how long you have to choose your next move.

Right-click to guard, press **Space** with a direction to dodge, or press **Enter** to return to the army. The [commander guide](docs/COMBAT_SYSTEM.md#the-commander-in-person) covers counters, spear attacks and aerial moves.

## Building a settlement

Build your barracks near the woods or the quarry. Builders carry every load back there, so a shorter walk means more supplies. To [recruit soldiers](docs/ECONOMY.md), grow food and build homes. Civilians walk from their homes to the barracks and join your reserve.

<p>
  <img src="docs/screenshots/city/carthage-harbour.webp" width="49%" alt="Carthage’s circular harbour and the bridge to its central island">
  <img src="docs/screenshots/city/rome-forum.webp" width="49%" alt="Temples and colonnades above the tiled roofs of Rome’s forum district">
</p>

## Multiplayer and replays

Choose **Multiplayer** to host a skirmish or join by address. Everyone needs the same build, operating system and maps. The default port is TCP `47624`. Pick a base and mark yourself **Ready**. **Shift+Enter** opens chat for everyone, including opponents.

Network matches disable direct commander control, saves and replay recording. In single-player, turn on **Record match** before a battle and open **Replays** afterwards. Keep the build and maps you recorded with.

## Building from source

The demo and releases can lag behind this branch. For the latest changes, build the game locally.

### Requirements

The game runs on 64-bit Linux, macOS and Windows with OpenGL 3.3 Core. For graphics troubleshooting, `--force-software` selects the lower-fidelity CPU renderer.

You’ll need CMake 3.21+, a C++20 compiler, Qt 6.4+ (Widgets, Network, Quick, QML, Quick Controls 2, SQL and OpenGL), OpenGL development files, Python 3 and FFmpeg with Vorbis support. The first build may download campaign map data.

On Debian, Ubuntu, Arch, Manjaro or macOS with Homebrew, `make install` installs the dependencies. Skip it if you already have them. On Windows, follow the [MSVC and Ninja build](.github/workflows/build-windows.yml).

```sh
git clone https://github.com/djeada/Standard-of-Iron.git
cd Standard-of-Iron
make install
make run
```

Run `make editor` for the map editor or `make test` for the [test suite](tests/README.md). To see the formations above in the game, run `make arena` and choose `battle_order_cannae` or `battle_order_zama` in the [Arena](tools/arena/README.md).

[Contributing](CONTRIBUTING.md) · [Architecture](docs/ARCHITECTURE.md) · [Rendering](docs/RENDERING_ARCHITECTURE.md) · [Pathfinding](docs/PATHFINDING_ARCHITECTURE.md) · [AI](docs/AI_ARCHITECTURE.md) · [Missions](docs/WORLD_AND_MISSIONS.md) · [Interface](docs/UI_DESIGN_SYSTEM.md) · [Audio](docs/AUDIO_SYSTEM.md)

The code is [MIT licensed](LICENSE). See the [third-party and asset licences](THIRD_PARTY_LICENSES.md) and [audio credits](AUDIO_LICENSES.md) for reuse terms.
