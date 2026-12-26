# Reviewing buildings in Standard of Iron

From a configured Qt 6 build, run these commands from the repository root.
Rebuild the target after changing authoring code or GLSL.

```sh
cmake --build build --target building_preview --parallel
build/bin/building_preview --shaders --only marketplace --tile 900 build/market-review
```

Open `build/market-review/contact_sheet.png` to compare four angles for Rome
and Carthage. Each available view also has its own PNG. Use a fresh directory
for each pass to keep comparisons side by side. Omit `--only` for one view
of each assembled scene. Filters match part of the output name, for example
`home`, `carthage_tenement`, `dock`, `iberians_gate` or `masonry_ladder`.

## Reviewing the entire catalog

```sh
build/bin/building_preview --catalog --shaders --states --tile 640 build/catalog
build/bin/building_preview --catalog --shaders --only gate_leaf build/leaves
build/bin/building_preview --audit
```

The first command currently produces 513 images. Each of the 171 static models
gets an intact, damaged and destroyed view. The catalog includes alternate homes,
farm stages, the basilica, barracks grounds, wall connections, walkways, gate
leaves and upgrades. Shared parts that keep their shape can look alike across
states. A gate frame and its leaves appear separately here. Use `--only gate`
without `--catalog` to see the assembled gates.

Both modes write individual PNGs, a `views.csv` manifest and numbered contact
sheets starting with `contact_sheet.png`. A missing view, unmatched filter or
failed write returns a nonzero exit status. The manifest counts captured parts,
which can differ from GPU draw calls after batching.

The preview reads model names and renderer keys from
`building_archetype_catalog()`. Register a new static variant and its renderer
keys there. The assembled view groups the keys across variants and adds the
two procedural markers for the Iron Sepulcher and the cursed gold vein.

## Repeating a detail shot

```sh
build/bin/building_preview --shaders --only home --variant 3 --states --tile 720 build/homes
build/bin/building_preview --shaders --only marketplace --tile 1024 \
  --eye -0.3 0.3 -1 --sun -0.38 0.75 -0.53 --focus -1.795 0.617 -2.066 --zoom 5 build/ware
build/bin/building_preview --audit --only home
```

- `--eye x y z` gives the direction from the subject to the camera. It replaces
  the preset angles. Keep some horizontal component so the camera has an up axis.
- `--sun x y z` points from the subject to the light. The positive Y axis is up.
- `--focus x y z` centers a crop on a world position. `--zoom 2` halves the
  field width. Variant selection can move a building to a different world position.
- `--states` compares intact, damaged and destroyed buildings at a fixed angle.
  `--time` sets the animation clock in seconds. Use identical settings for comparisons.
- `--audit` checks the authored facades for competing surfaces across damage
  states. Inspect silhouettes, shadows and prop placement in the PNGs as well.

## Rendering

The default path is the software rasterizer. With `--shaders` the preview builds
the current building meshes in memory, even if an old pack is installed. It
measures the authored parts for framing, submits static instances and dynamic
draws to the game backend, and reads back the resolved framebuffer. The
executable embeds the shader sources and includes. Shadows and post-processing
depend on the active graphics settings. The isolated view omits the surrounding
map and simulation.

Desktop OpenGL 3.3 core or newer is required. On Linux, if the Qt offscreen
plugin cannot create a context, a Mesa software renderer under Xvfb can provide
a display.

```sh
xvfb-run -a env QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 \
  build/bin/building_preview --shaders --only home build/headless-review
```

## Visual references

The transport jars use two late third-century BCE reference families.
The [Greco-Italic amphora](https://pomorskimuzej.si/en/digital-collections/archaeology-underwater-finds/inv-no-07-greco-italic-amphora)
informs the angular shoulder, projecting lip and neck handles. The
[Punic Van der Werff 3](https://archaeologydataservice.ac.uk/archives/view/amphora_ahrb_2005/details.cfm?id=368)
informs the long body, small ears and tapered foot. Both can occur in traded
cargo. Standing transport jars have supports. Household vessels use broader feet.

[The Punic town of Kerkouane](https://www.patrimoinedetunisie.com.tn/en/sites/kerkouane/)
provides an earlier regional reference for domestic water collection, wells
and drainage. The buildings retain the game's scale, faction colours and
readable silhouettes. Painted bands, displays and fixtures are interpretations.
