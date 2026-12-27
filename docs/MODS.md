# Community mods

A mod is a folder of data for single-player games. You can make a mission, give its soldiers new names and stats, or supply a battlefield, translations, audio and animations. Mods run without scripts, plugins or changes to the game installation. Only install content from people you trust.

## Play The Last Watch

1. Open **Mods → Open folder** from the main menu. You can also run the game with `--print-data-paths` and look for `SOI_MODS_DIR`.
2. Copy the entire [Hillwatch folder](../examples/mods/hillwatch) into that directory. Check that the file is at `mods/hillwatch/manifest.json`. Unpack any archive first.
3. Choose **Refresh**, select **Hillwatch**, choose **Enable** and restart the game.
4. Open **Missions → The Last Watch**. The first three spearmen are Hill Guard. Hold the western cart gate, then send your reserve east for the second wave. Switch to German to see **Die letzte Wache**.

To return to the original game, choose **Mods → Disable all**, confirm and restart. You can leave the files in place. If a broken selection stops you reaching the menu, close the game and move `enabled.json` out of the mods folder. The game starts with the base content when the selection is missing or invalid.

## Read the Mods screen

**Active** counts packages in the running game. **Selected** counts the packages saved for the next launch. Each selected package shows its load position once the selection is valid. You can select the folder path and copy it, or use **Open folder**. Move through the list with the arrow keys and press **Enter** or **Space** to toggle a package.

| What you see            | What to do                                                                                                                                                                             |
| ----------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| On or off after restart | Restart once after making all your changes. A rejected edit leaves your last valid selection in place.                                                                                 |
| Blocked                 | Resolve the error and choose **Refresh**. A blocked selection starts the base game on the next launch.                                                                                 |
| Folder missing          | Restore the folder or select the missing entry and choose **Disable**. Disable any dependent mods first. If several files are missing, **Disable all** lets you rebuild the selection. |
| Duplicate package ID    | Move one of the listed folders outside the mods directory. Renaming a folder leaves its manifest ID unchanged.                                                                         |
| JSON error              | Open the indicated file at the reported line and column. Check the preceding comma, quote or bracket too.                                                                              |

## Make your first mod

Copy [Hillwatch](../examples/mods/hillwatch) and rename its folder. Change `hillwatch` in the manifest and mission IDs to your own ID, including references in `troops`, `nations` and the mission's `player_setup`. Give the mission a distinct title. Remove the `translations` entry or give the new source strings their own translations. Two packages cannot translate the same source text in the same language.

A small working manifest for an existing mission file looks like this.

```json
{
    "schema": 1,
    "engine": "0.4",
    "id": "riverguard",
    "version": "1.0.0",
    "name": "River Guard",
    "missions": ["ford.json"]
}
```

The mission file needs its own ID, such as `riverguard.ford`. Use [last_watch.json](../examples/mods/hillwatch/last_watch.json) as a template. If you only copy the mission, replace its `hillwatch.levy` nation with `roman_republic`. Keep the map path and unit positions together until you have a playable first version.

### Manifest rules

- Use UTF-8 JSON. The five fields above the content list are required. Schema 1 matches the engine's major and minor version exactly. Patch updates within 0.4 are compatible. Use three decimal components for your mod version.
- Package IDs start with a lowercase ASCII letter and contain up to 48 lowercase letters, digits, underscores or hyphens. Troop, nation and mission IDs use `package.local_id` with the same rules for each part. Each content ID has one owner. Duplicate package IDs invalidate both copies.
- Optional metadata includes `description`, `author` and `license`. Use plain text. Unknown fields in the manifest, troop definitions and nation presets are errors. Check the spelling and the reported entry if validation fails.
- `"dependencies": ["riverguard"]` requires players to enable River Guard first. List every other package whose units or nations you reference. `"load_after": ["riverguard"]` only orders the two packages when both are enabled. Among packages ready to load, the first ID in alphabetical order wins. Cycles are errors.
- Declare files individually using relative paths with forward slashes. Absolute paths, parent paths and symbolic links are rejected. The manifest limit is 1 MiB. Each list or asset table accepts up to 128 entries. Up to 128 packages and 512 MiB of declared content files can be active together.

## What you can add

| Manifest field | What the game loads                                                                                                                           |
| -------------- | --------------------------------------------------------------------------------------------------------------------------------------------- |
| `troops`       | An array of named variants with `id`, `name` and a stock troop `base`.                                                                        |
| `nations`      | An array of named presets with `id`, `name`, a stock nation `base` and an optional `troops` table.                                            |
| `missions`     | An array of standalone mission filenames, up to 4 MiB each. Each needs a title, map path and victory conditions.                              |
| `maps`         | An array of skirmish map filenames exported with player map version 1. Include at least two players.                                          |
| `battlefields` | An array of mission-only map filenames. These stay out of Skirmish. Both kinds of map allow 10–1000 cells per side and up to 16 MiB per file. |
| `translations` | Language codes mapped to JSON filenames, up to 2 MiB each.                                                                                    |
| `audio`        | Primary track IDs mapped to local Ogg or WAV files, up to 64 MiB each.                                                                        |
| `animations`   | Stock species filenames mapped to uncompressed BPAT files of the same species, up to 64 MiB each.                                             |

### Units and nations

See the [Hill Guard definition](../examples/mods/hillwatch/manifest.json). A variant inherits its model, commands, weapons and behavior from its base. You can set whole-number `health` (1–1,000,000), `melee_damage` and `ranged_damage` (0–100,000), plus `speed` (0.1–100) and `vision_range` (0.1–500). Changing damage does not give a soldier a new weapon.

A nation can map a stock troop to a variant of the same base, as in `"troops": {"spearman": "hillwatch.guard"}`. The mapping applies to authored forces and waves. A squad's own nation takes precedence over its owner's preset. An explicit `"type": "hillwatch.guard"` takes precedence over both. You can also place variants directly in map spawns. Recruitment menus, AI production and the underlying faction rules still use the stock roster.

### Maps and missions

Use an existing battlefield like `":/assets/maps/map_sallow_ford.json"` or declare your own. For example, put `ford.json` and `terrain.json` side by side, list `"battlefields": ["terrain.json"]` in the manifest and set `"map_path": "terrain.json"` in the mission. The mission resolves paths from its own directory. The manifest resolves paths from the package root.

### Translations and asset replacements

Game content is added by ID. Audio and animation entries replace an existing asset for the entire active session. Translation tables merge by language and exact source text. If two packages claim the same replacement or translation, the selection fails with an error. Reordering cannot silently replace another mod's work.

- For text, use `"translations": {"de": "de.json"}` and a [dictionary of English strings and translations](../examples/mods/hillwatch/de.json). Supported codes are `en`, `de`, `es`, `pt_br`, `ar`, `tr`, `pl`, `ru`, `fr` and `it`. Only mission, map, nation and unit text uses these dictionaries.
- For sound, use a primary ID from the [audio manifest](../assets/audio/audio_manifest.json), for example `"audio": {"voice.roman.archer": "archer.ogg"}`. The game keeps the original playback policy and aliases. The loader checks file signatures. Play the sound in game to verify decoding.
- For poses, use a filename from the [BPAT registry](../animation/bpat/bpat_registry.cpp), for example `"animations": {"horse.bpat": "cavalry.bpat"}`. Preserve the species, skeleton and clip names used by the game. Use assets you have permission to share.

## Check and share a release

From the repository root, after [configuring the build](../README.md#building-from-source), run the following commands.

```sh
cmake --build build --target content_validator
./build/bin/content_validator --mods examples/mods
```

Pass a **parent folder** containing your mod and its dependencies. The validator checks every package together, prints their load order and checks mission content without changing the player's selection. The example should report `Mod order: hillwatch`. Share just your package folder with its manifest, declared files, license and any dependency instructions. Leave out `enabled.json`, saves and replays.

**Refresh** rescans packages and reloads translation tables when the saved selection matches the running content. Reopen the mission list to see updated text. If a restart is pending, restart before testing a translation. Close the game before editing other files.

Each active set has its own saves and replays under `mod-profiles`. Changing a manifest, version, load order or gameplay asset can create a new profile. Translation table edits alone preserve it. Keep a copy of the exact versions you played. Mission saves can find the same mission and its battlefield after you rename a package folder. Keep the original installation paths for skirmish saves and replays. To play multiplayer, disable all mods and restart.
