# Map editor release check

Run on fresh Windows, macOS and Linux accounts without a checkout, Python or Qt SDK installed. Use the actual signed release candidate on platforms with signing. Record OS, architecture, build revision, package hash, installation path, results and any failure screenshots. The packaging workflows smoke-test opening the editor and the depot checks require the editor, Qt Widgets, platform plugins, content and notices. This checklist covers the installed user journey.

- [ ] Install the candidate with the game directory read-only to the player. Open Skirmish → Editor. Check the theme, menus, icons and F1 guide.
- [ ] Follow the [player guide](MAP_EDITOR.md). Save a draft, edit it and use Save As. Confirm both copies are outside the install and exports folders. Cancel closing with unsaved edits and check that they remain.
- [ ] Try a one-sided map. Export must explain the missing opponent. Add a second side, a road and a hill. Playtest with F5. End the test and export the edited map.
- [ ] Confirm My Maps → Refresh shows the title and preview. Start a game and issue an order to a unit. Check that the battlefield and starting camps match. Check multiplayer only lists shipped maps.
- [ ] Quit both applications and relaunch. Check that the export still launches and the draft reopens. Change a landmark, cancel replacing the export and check that the old copy still plays. Confirm replacement, refresh and check that the landmark changes.
- [ ] Try saving a bundled battlefield. Confirm the editor prompts for a copy. Compare install contents with the original package.

Leave the Steam level editor feature unchecked until the installed build has passed this check on all supported platforms.
