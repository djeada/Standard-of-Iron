# Make a skirmish map

Open **Skirmish → Editor** in Standard of Iron. From a source checkout, run `make editor` at the repository root. Press **F1** for the short guide and the location of your exported maps.

The editor opens in **Blueprint** so you can edit immediately. Use **F6** to switch to **Painted** for a terrain preview. Press **F6** again to resume editing while a preview is rendering.

1. Choose **File → New** or **File → Open** and pick a battlefield JSON file. Use **Edit → Resize Map** before placing units if you want to change the size.
2. In **Tools**, set **Place for** to **Player 1**. Choose a troop or building and click to place it. Do the same for **Player 2**, leaving space between the two sides. Neutral objects do not count as opponents. If you place barracks, provide a starting barracks for each player.
3. Add terrain. Click twice to draw a path. Scroll to zoom, drag to pan, and double-click an object to edit it. Use **Problems** to find invalid placements.
4. Save your draft with **File → Save**. Choose **Save As** for a separate copy. Opening a packaged map or export and pressing Save prompts for a draft location.
5. Press **F5** for a temporary playtest with your unsaved changes. **Shift+F5** lets you choose a side. Closing the editor also closes this test.
6. Use **File → Export to My Maps**. Pick a name of up to 60 characters, starting with a letter or number. Spaces, apostrophes, underscores and hyphens are allowed. Review any validation errors. The editor asks before replacing an export.
7. In **Skirmish → My Maps**, pick the exported battlefield. Choose **Refresh** if that list is already open. Choose **Built-in** to return to the shipped maps.

An export is an independent playable copy. Save your edits to your draft, then export again under the same name to update the game. Keep your draft if you remove an export. To back up your work, copy both folders below.

## Check a route

Choose **Test → Inspect Path**, select **Light** or **Heavy**, then click a start and a destination. Drag to pan. A solid green line reaches the chosen cell. A dashed red line connects the two clicks when the route falls short. The panel explains why. Change the movement class to compare the same endpoints. Press **Esc** to return to editing and **Ctrl+Shift+W** to hide the overlay.

Light troops such as archers can enter forest cells. Line infantry, cavalry, elephants and siege engines follow heavy routes. Both use the game's single-body routing clearance. Open **Legend** for the terrain colours. Orange marks a one-cell lane. A ring shows the area around an authored ground spawn that the game keeps clear of generated props. A red slash warns that the spawn itself is blocked or that fewer than two of its four neighbouring approaches are clear.

To test a crossing, draw a river from edge to edge and inspect a route between the banks. Add a bridge and check the same two points again. The [walkability tests](../tests/tools/map_editor_walkability_test.cpp) exercise both layouts with the [game pathfinder](PATHFINDING_ARCHITECTURE.md).

The preview uses the current draft, including solid scenery, buildings and initial gate positions. Edits clear the old route while the overlay updates. The preview requires a tile size of 1. Use **F5** to check changes in gate state, moving formations, crowded crossings, wall walkers and spawn relocation.

## Where files live

| System  | Personal data folder                                                         |
| ------- | ---------------------------------------------------------------------------- |
| Windows | `%LOCALAPPDATA%/standard_of_iron`                                            |
| macOS   | `~/Library/Application Support/standard_of_iron`                             |
| Linux   | `$XDG_DATA_HOME/standard_of_iron`, usually `~/.local/share/standard_of_iron` |

New drafts default to the **drafts** folder or your last writable location. Playable exports live directly in the **maps** folder. If a map is missing, open the draft in the editor and export again. Only use maps from sources you trust.

## Compatibility

My Maps supports local single-player skirmish battlefields. Version 1 is the game's UTF-8 battlefield JSON with top-level `"player_map_version": 1`. The supported grid is 10–1000 cells on each side. Exports must fit in 16 MiB, pass the game loader and editor error checks, and have troops or buildings for two or more players. Terrain warnings are advisory. The game regenerates previews from geometry and excludes linked files, invalid documents, unversioned drafts and unrecognized format versions from My Maps.

The editor also opens unversioned battlefield drafts and [mission definitions](WORLD_AND_MISSIONS.md#missions) with `map_path` and `player_setup`. Keep a mission together with its linked battlefield and use **Playtest** for it. Mission objectives, campaign worlds and multiplayer distribution are outside the skirmish export format. Generator and advanced placement audit features require the developer scripts. You can make and play a map without them. Keep a backup before editing with a new game release.
