# Rendering and Animation

A crowded frame of Standard of Iron holds a thousand buildings, several thousand
animated soldiers, horses and elephants, a terrain shaded at three scales,
grass, trees, rivers, weather and fog of war. It all has to arrive a hundred
times a second, on an ordinary graphics card, without ever reading the game while
the game is changing it. This document explains how.

## The renderer draws a published moment

The simulation and the renderer run on different threads at different rates.
They meet at the _render snapshot_: when a simulation tick ends, it publishes a
frozen copy of everything needed to draw that moment. The render thread picks up
the newest snapshot and draws from it while the simulation is already working on
the next tick.

```text
simulation thread               render thread (Qt Quick scene graph)
─────────────────               ───────────────────────────────────
tick N  ──publish──► snapshot N ──► scene walk ─► draw queue ─► backend ─► GPU
tick N+1                             (camera, animation time, effects advance here)
```

If no snapshot is available, the frame is skipped. There is deliberately no
fallback that reads the live world, because that would create a second,
unsynchronised path to every component. The rule buys three things at once: the
frame sees one consistent moment, the simulation stays the only thing that
changes gameplay state, and every renderer cache (GPU buffers, animation state,
baked meshes) can be thrown away and rebuilt from the next snapshot.

`ui/gl_view.cpp` hosts the frame. Qt calls `GLView::GLRenderer::render()` on the
scene-graph thread with the GL context current; the simulation meanwhile runs on
its own `QThread`. A frame then passes through three stages:

1. **The scene walk** (`render/scene/scene_walk.cpp`) turns the snapshot into
   work. It collects units, buildings and props, sorts them by visibility (in
   view, under fog, culled), and hands each to the renderer for its kind.
2. **The draw queue** (`Render::GL::DrawQueue`) collects typed commands from
   every renderer. Because nothing is drawn yet, the queue can sort and batch
   the whole frame in one place. Each command's sort key and resource pointers
   are computed once into a compact entry, and the queue sorts those.
3. **The backend** (`IRenderBackend`) executes the queue. The OpenGL backend
   owns every buffer, texture, shader, pass and timer query. A real CPU
   rasteriser, `SoftwareBackend`, stands behind the same interface for
   machines without a working driver (`--force-software`).

### QSG render-thread stages

One frame, in the order the code runs it:

1. `GameEngine::simulate(dt)` ticks on the simulation thread, sixty times a
   second, and publishes the snapshot. `GameEngine::update_presentation(dt)`
   follows on the same thread and publishes a `PresentationFrame`: the camera, the
   light, the weather, the fog of war, the selection and the markers.
   (`GameEngine::update(dt)` is both, for single-threaded callers such as tests
   and tools.)
2. The render thread waits until the next picture is due (`FrameCadence`) and
   until the graphics card has no more than one picture left to draw. Waiting
   before the picture instead of after it keeps what the player sees young.
3. `GameEngine::render(width, height)` takes the newest `PresentationFrame`, and
   `BattlefieldPresenter` sets up the renderer from it. Then
   `Renderer::render_world(world)` walks the snapshot.
4. `Renderer::end_frame()` sorts the draw queue and `Backend::execute(...)` plays
   it back in OpenGL.

### Why the picture does not shake

Ticks and pictures come at different rates. A picture that shows the newest tick
moves the view by no step, by one or by two, and it shudders however fast it is
drawn. So the simulation records where the camera and the commander stand at each
tick in a `MotionTrack`, and a picture asks for the place they had at its own
moment, a little more than one tick ago.

A `PresentationFrame` is frozen and handed over whole. The simulation never calls
the renderer: a call would land in the middle of a picture and put two cameras or
two lights into it. `scripts/check-frame-lock.py` keeps both sides to that. A value
the picture needs goes into the `PresentationFrame`.

Each phase is timed through `Render::Profiling::global_profile()`. A GUI handler
that holds the frame lock must never wait on the render thread.

Every world frame is assembled in the same order by `Renderer::render_frame`:
the host (the game, or the Arena) supplies the terrain and the overlays
(projectiles, markers), and the renderer decides when each pass runs: shadows,
opaque world, transparent world, post-processing.

## How the code is layered

`render/` is a stack of folders, and a file may include its own folder or one
below it, never above. `scripts/check-render-layers.py` enforces the order:

| Layer                           | Holds                                                                                                     |
| ------------------------------- | --------------------------------------------------------------------------------------------------------- |
| `math`, `profiling`, `software` | math and hashing, frame counters, the CPU rasteriser                                                      |
| `geom`                          | CPU-side meshes with their coarser versions, instance data, procedural props, the campaign map's geometry |
| `gl`                            | GL wrappers: buffers, textures, shaders, GPU-side mesh tables                                             |
| `frame`                         | what a frame is made of: commands, the draw queue, the submitter, graphics settings, passes               |
| `cache`                         | the packs that ready-made models lie in, and merged building meshes                                       |
| `backend`                       | the OpenGL and software backends, the campaign map renderer                                               |
| `ground`                        | terrain, roads, water, scatter, fog                                                                       |
| `creature`                      | skeletons, baking, animation, and each species                                                            |
| `equipment`                     | armour, weapons and nation palettes                                                                       |
| `entity`                        | buildings, units, siege engines and effects, per nation                                                   |
| `overlay`                       | projectiles, rafts, range rings, order markers                                                            |
| `scene`                         | the `Renderer`, the scene walk, template prewarm                                                          |

Only `gl` and `backend` may touch OpenGL. Everything from `ground` upward draws
through a `FrameSubmitter` interface and reaches shared GPU objects through a
plain view of them, so terrain or a building renderer never includes a GL
header. Above the renderer, `scripts/check-gl-confinement.py` keeps OpenGL out
of `app/`, `game/`, `ui/` and the rest, and `scripts/check-render-file-size.py`
keeps every file in `render/` under a thousand lines.

## Graphics presets

The player picks Low, Medium, High or Ultra. Each preset
(`render/frame/graphics_settings.h`) is an immutable table, swapped in whole, so
the render thread never sees half a change:

|                                | Low   | Medium            | High                        | Ultra   |
| ------------------------------ | ----- | ----------------- | --------------------------- | ------- |
| Shader tier                    | Low   | Medium            | High                        | Ultra   |
| How far a model may be off     | 1 px  | 0.5 px            | 0.36 px                     | 0.36 px |
| Creature distance cull         | 120 m | 200 m             | off                         | off     |
| Sun shadows                    | off   | 2 cascades, 1024² | 4 cascades, 4096², to 200 m | same    |
| Bloom, ambient occlusion, FXAA | off   | on                | on                          | on      |
| God rays                       | off   | off               | on                          | on      |
| Rain particles                 | 30%   | 60%               | 100%                        | 100%    |
| Grass density                  | 0.30  | 0.65              | 1.00                        | 1.00    |

A preset changes what things cost to draw, never what is true: thinner grass on
Low does not change walkability, cover or terrain height. Performance work on High
and Ultra must keep the picture the same rather than reduce it.

Low is the preset that must run on a GL 3.3 driver: old integrated GPUs and
Mesa's software rasteriser. Every 4.x feature (compute culling, indirect draws,
persistent buffers) sits behind a capability probe with a 3.3 fallback. Low and
Medium also draw fewer pixels: Low renders at 0.8 scale and at most about one
megapixel, so a HiDPI laptop does not shade 4K on an integrated chip. On the very
first launch the game classifies the adapter, starts software and low-end GPUs on
Low, and saves that choice. It never steps quality down on its own after that.

## As much detail as the screen can show

A soldier has 24,000 triangles. Two metres from the camera all of them can be seen.
In a battle he is thirty pixels tall, and most of his triangles are smaller than a
pixel: they cost as much as before and only make the picture flicker.

So every model carries coarser versions of itself (`render/geom/detail_levels.h`),
made by the asset tools when the game is built. Each knows how far its surface is off
the original. `DetailView` turns the distance into the error nobody can see there, a
share of a pixel, and the draw takes the coarsest version within it. The same rule
picks versions for the shadow maps, with a share of a texel. It holds for houses,
props, trees, soldiers and animals alike, so no kind of object needs code of its own,
and a new model gets its versions without anybody asking for them.

| Step                          | Makes versions of                                              |
| ----------------------------- | -------------------------------------------------------------- |
| `render/geom/detail_build.h`  | anything rigid: houses, walls, trees, props                    |
| `render/geom/rigged_detail.h` | bodies and equipment, checked in the poses that bend them most |
| `render/geom/far_figure.h`    | a body and all it wears as one model, for when it is small     |

The distant figure leaves out what armour covers from every side and parts that would
not fill a quarter of a pixel. It is what an army is mostly drawn from.

A few rules keep this invisible:

- Pieces of a building that touch run into each other a little. Where one ends exactly
  at the next, a version that rounds both opens a gap
  (`render/entity/building_blocks.cpp`).
- A model is packed into 16-bit coordinates (`packed_corner.h`). All versions of it use
  the same corners, so they never drift apart.
- The packs are `assets/meshes/*.smpk` and `*.rmpk`. The build bakes them, and a model
  that is missing from them is drawn in full detail at any distance.

## Everybody in one piece

A creature is one command, whatever it wears. `CreatureFrame` gathers all of a frame's
creatures from the queue: it writes place, colours and pose of each into one buffer,
which is sent before the first draw, and sorts them into draws for the picture and for
every shadow map. An upload between two draws makes the graphics card finish the first
before it may start the second, and once cost more than drawing the army did. What
every pass sends goes through `FrameStream` for the same reason.

There is no multisampling. The world renders into a single-sample HDR target and
only the final composite reaches Qt's framebuffer, so multisampling that
framebuffer would smooth one fullscreen triangle; FXAA does the work instead.

## The ground

The terrain is a height field split into chunks. Every grid quad is cut along
the same diagonal, and one function, `sample_triangulated_height`, answers "how
high is the ground here" by that triangulation. Feet, wheels, buildings, the
camera and mouse picking all use it, so everything stands on the surface that is
actually drawn rather than on a smoothed approximation of it.

The terrain shader works at three scales, because a battlefield is seen from
60 m up and a hillside from 2 m away:

- **Regional drift.** Grass blends between a sun-cured and a deep-sward tone
  over hundreds of metres, so a meadow does not read as one flat green.
- **Painted sward.** Up close the grass surface is drawn as overlapping tufts:
  fans of blades leaning one way, dark at the root and light at the tip, instead
  of noise, which looked like green felt from the play camera.
- **Rock.** Steep faces are textured by triplanar projection with strata in two
  bands, a light lip and a dark undercut. Interpolating texture coordinates
  between projections had smeared them into swirls.

Each map bakes a noise atlas and a micro-detail texture at load time. The shader
is compiled twice: a baked variant that relies on them, and a fallback that
generates its noise procedurally if the bake failed.

**Scatter** is everything that grows or lies on the ground: grass, flowers,
stones, four tree species, boulders, ore veins and the other world props. Each
kind is one layer with three stages. A _generator_ places instances
deterministically from the map's seed. A _sync_ step turns them into an
instance buffer when the map or the props change. A _submit_ step draws them each
frame. Repetition is broken with clustered density noise seeded per layer, so
trees gather into copses and stones into drifts instead of an even sprinkle.

**Water** has a depth gradient, a shore band and foam, all driven by distance to
the shore. Valley fog gathers in patches over low ground, capped in opacity and
broken up by drifting noise; a uniform veil had tinted whole river maps teal.

**Light** is shared through `scene/environment_lighting.h`: sun direction and
colour, sky and ground terms, fog, exposure, cloud cover. Two fill terms every
material picks up make shadows feel outdoor rather than black: sunlight bounced
off the ground, and sky light. The final composite applies a display gamma; for
a long time there was none anywhere in the pipeline, and daylight battles looked
dim and muddy.

Buildings sit _in_ the soil: their wall faces darken and warm near their ground
contact. The static building batch draws first, so the terrain hidden behind it
fails the depth test and is never shaded.

## Fog of war

The fog has three layers, and it must hide everything, not just units:

1. **The terrain under unexplored ground** is shaded dark, and a mottled veil
   lies over it. Explored but unwatched ground is dimmed instead.
2. **Scatter obeys the same rule.** Every scatter layer (grass, flowers, trees,
   stone, ore, ruins, shrines) is drawn only on ground the player has charted.
   None of them can opt out, so the fog cannot be read by looking for trees.
3. **Remembered landscape.** In explored but unwatched ground the player sees
   the landscape as they last saw it. A tree felled or a vein worked out behind
   the fog keeps standing until the player looks again, and a shrine raised out
   of sight stays hidden (`RememberedWorldProps`). The gather highlights and
   resource picking follow the same remembered list, so a highlight ring cannot
   give away what changed either.

The minimap applies the same rules (see below). Strongholds are the one
exception: a village is shown in its owner's colour even through the fog,
because villages are the territorial objective and their location is common
knowledge.

## Bodies and animation

Thousands of soldiers animate every frame, and the trick is to do the expensive
work once, at build time.

### Baked at build time

`tools/bpat_baker` runs during the build. For every species (humanoid, sword,
spear and skeleton humanoids, horse, elephant, sheep, wolf and the other
wildlife) it poses every joint of every frame of every clip and writes the
result as a **BPAT** file: a bone-palette animation texture. For each frame, a
BPAT stores one skinning matrix per bone, along with:

- **five timing markers per clip** as normalised phases (for instance the moment
  a blade connects), so gameplay events follow the animation rather than a
  guessed frame number;
- **per-frame foot contact**, the height of the lowest sole, so grounding needs
  no geometry search at runtime;
- **sockets**, named attachment points on a bone (a hand, a saddle, a howdah);
- the bind pose and bone hierarchy, so local joint rotations can be recovered
  for blending.

The format is versioned and validated on load (`animation/bpat/bpat_format.h`
and `bpat_reader.cpp`): a file with the wrong version, an out-of-range name or a
bone parent that does not precede its child is rejected outright. A skeleton has
at most 64 bones.

Static geometry is baked the same way. Every building and every set of equipment
a troop carries is assembled from primitive parts (spheres, cylinders, boxes) in
C++, and the baker runs that same C++ once and merges each into one mesh. The
game loads the merged result. `building_archetype_catalog()` is the only way to
get a building drawn: add a descriptor there and it is baked on the next build.
Primitives are tessellated to a fixed geometric accuracy rather than a fixed
segment count, so a small rivet gets few triangles and a large dome many.

Props that need a hand rather than a box, such as statues, ruins, graves and
fallen trees, are sculpted. `render/geom/sculpt` describes each one as a handful
of solids (a limb, a pleated cloak, a broken wall) that melt into or cut away
from each other. It turns them into triangles, thins out the flat stretches and
notes for every corner what it is made of and how much of the sky it sees, which
is where dirt, moss and worn edges come from. That takes a second or two, so
`tools/prop_baker` does it during the build and writes `props.smpk`; the
sculptor itself is never linked into the game. To add a prop, build it in
`render/geom/sculpt`, give it a name in `sculpted_props.h` and a case in
`workshop.cpp`, and upload it with `upload_sculpted_prop()`. All of them share
the surfaces in `assets/shaders/include/carved_surface.glsl`.

A map only says that a statue stands somewhere. Whom it shows is decided by the
place (`render/ground/scatter/statue_casting.h`). Roman land has magistrates,
Minerva, Victory and the she-wolf; Punic land has Baal Hammon, Tanit, priests and
the war elephant, and rows of votive stones where many stand together. Each has its
own keepers for its graves, a fallen Hercules lies among ruins, the two at a gate
match, and neighbours along a street differ. The land belongs to whoever built most
of the buildings on the map; `biome.heritage` (`roman_republic` or `carthage`)
overrides that, as on Zama, where Rome owns the camps and Carthage the soil. A land
that belongs to neither shows both.

The game is set in 218 to 201 BC, and a statue shows no dress, weapon or sign that
came later. Each figure follows an ancient find or text, which the comment at the
top of its file names: the magistrate wears the short toga of the Arringatore, and
Victory lands on a ship's prow, because her globe only came with Octavian.

Horses and elephants are authored, skinned models compiled into packages
(`.cmesh`) with exact, tested topology. The horse has 2,182 triangles, 50 joints
and 13 authored actions; the elephant has 760 triangles and 32 joints. A changed
vertex count fails a test, because it usually means an unintended export.
Riders and howdahs ride on animated attachment frames that follow the back bone,
not on fixed offsets.

A commander led in person rides an animal that is an entity of its own. Before
anybody is drawn, `seat_riders()` puts the animal under the spot where he is
drawn this frame and leaves him a `RiderSeatComponent`: the saddle, or the
boards of the howdah. On a horse a `SeatOverlay` layer gives him a rider's hips
and legs, `turn_trunk()` turns him at the waist to where he looks, and his arms
play the clips they play on foot.

### Each frame at runtime

For each creature, every frame:

1. **Sample.** `sample_anim_state()` reads what the snapshot says about the
   entity: moving, attacking, guarding, dying, how fast.
2. **Decide.** `resolve_pose()` collapses those facts into one `PoseIntent`, in
   strict priority: dying, dead, hit reaction, attacking, … walk, idle.
3. **Look up.** The intent indexes a precomputed per-archetype table to give a
   clip, with no string lookups on the hot path.
4. **Play.** A normalised phase becomes a frame and a blend weight, and the bone
   palette is read straight from the BPAT. No skeleton is solved.
5. **Skin.** The palette is uploaded as a texture and the vertex shader skins the
   body on the GPU.

Bone palettes use a pooled allocator, so submission allocates nothing per frame.
Distant herds on Low are cheaper still: species that ship a prebaked minimal
snapshot are drawn at the lowest detail as one static mesh per body.

### Making it look alive

Baked clips alone look mechanical, so a few layers sit on top:

- **Gait is measured, not declared.** A soldier's walk or run comes from how
  fast its drawn position actually moves, so legs never pedal on the spot and
  never skate. Walking keeps each foot planted for 60% of the cycle with an
  upright torso; running cuts ground contact to 32%, with two flight windows per
  stride and a deeper lean. Starting and
  stopping crossfade between stand, walk and run instead of cutting mid-stride.
- **Weapons decide the clips.** A bow, a sword, a spear or a sling in hand picks
  the melee and ranged clips, so a slinger never swings like a legionary.
- **The hit lands when the blade arrives.** A swing is a small state machine,
  and damage is applied at the clip's strike marker rather than on the trigger
  frame. Swings follow continuous arcs, and arm reach is clamped so a hand never
  stretches past the arm.
- **Transitions blend from what was on screen.** When several state changes land
  at once (a run meeting a melee lock, a hit mid-swing), the transition stage
  fades from the exact mix that was displayed last frame rather than from either
  rule's idea of it. Eight Arena gauntlets replay these hand-overs.
- **The dead stay a while.** A soldier falls in a collapse picked by the
  direction of the killing blow, lies for 8 seconds, then sinks into the ground
  rather than blinking out. Bodies are anchored to the world rather than to the squad that lost them. Above
  96 settled bodies the oldest start sinking early.

Horses and elephants share one parametric gait core for bob, phase and leg
timing. The elephant has no authored locomotion, so its walk (a lateral
sequence) is synthesised at bake time.

## Buildings and nations

Each nation's buildings are authored in plain C++ under
`render/entity/nations/<nation>/`: parts, materials and a palette, with no draw
calls. A shared motif kit gives every Roman building its red tile, ochre render
and pediments, and every Punic one its whitewash over basalt, flat roofs and
painted bands. Fortifications share one crown per nation
(`render/entity/building_battlements.h`): Rome builds square merlons under a
flat capstone and roofs its towers with hipped tile, Carthage builds leaning
walls under a flaring gorge cornice with round-headed merlons. Walls, gates,
towers and barracks all use that one module at one size, so a city's skyline
reads as a single hand. Ornament is kept to a few large shapes; a part too
small to read at play distance is left out. Colour is owned in one place
(`render/equipment/material_palette.h`). A troop's uniform cloth, shield face
and details take the owner's dye mixed with the troop's own swatch, while metal
and leather keep their natural colour.

Cities follow a written visual grammar, because a city of good buildings can
still read as a holiday village. It must work at three distances: skyline and
landmarks from the air, rooflines and street walls at play distance, and doors,
sills and wares from the commander's eye. The rules come before the buildings:
streets have walls, blocks have courts, heights are grouped by district, landmarks
are few and stand on an axis, density falls away towards the edge, and paving
follows use. Rome builds a grid of insulae around a forum; Carthage builds dense,
cubic, whitewashed lanes.

## Shadows and light sources

Sun shadows are cascaded, fitted to the view, and capped in how many rigged
bodies may cast into each cascade. In a crowded siege it was the shadow pass,
not the simulation, that limited the frame. Contact shadows have their own
budget, so grounding cues survive on presets with no sun shadows at all. A
horse or elephant gets that round contact shadow only where the sun shadow
does not reach it; close to the camera, where it casts a real one, it has no
second shadow underneath. Soldiers cast through their body mesh alone. Local
lights from fires and torches are collected separately, faded by distance and
capped per pixel on Low.

## The minimap

The minimap is an inked military chart rather than a radar screen: historical
pigments (woad, iron oxide, verdigris, Tyrian purple) with near-black outlines,
cartographic glyphs for buildings, and a compass rose. It is built from four
cached raster layers and one live QML overlay:

- the parchment base with terrain, rivers and settlement landmarks, baked once
  per map;
- the fog layer, unit markers and ownership, rebuilt only when their inputs
  change (each marker's visual properties are hashed);
- a vector QML layer for anything that animates, such as alerts, destinations
  and capture arcs, which therefore never asks the simulation to repaint.

The baked base shows that a settlement exists; the live layer shows who holds
it. Enemy events are hidden unless they pass the same visibility test as unit
markers, so a battle between two computer players inside unscouted fog stays
invisible. Alerts are throttled by a 60 ms budget gate and a per-kind,
per-cell cooldown, so a big melee does not turn the map into a strobe.

`Minimap::world_to_pixel` takes grid coordinates, rotated by the map's camera
yaw (225° by default). Passing world coordinates is the classic mistake.

## Finding a rendering bug

A visual bug is easier to fix once you know which stage produced it:

- **An entity is missing or has the wrong owner:** the snapshot is wrong. Look at
  what the simulation published.
- **The snapshot has it but nothing draws it:** the scene walk (collection and
  visibility classing in `scene_collect.cpp`, dispatch in
  `scene_unit_submit.cpp`).
- **It is drawn wrongly ordered or batched:** the draw queue.
- **The queue is right but the pixels are wrong:** the backend or a shader.
- **The entity is right but its pose or material lags:** a renderer cache key or
  content generation is stale.

Arena reproduces most visual states on the real renderer, and its captures are
the usual evidence for a fix. `HumanoidGoldenParity` and `QuadrupedGoldenParity`
replay fixed poses through the whole creature pipeline and compare every draw
with goldens in `tests/render/creature/golden/`. Run them from the repository
root; set `SOI_WRITE_HUMANOID_GOLDEN=1` or `SOI_WRITE_QUADRUPED_GOLDEN=1` to
regenerate.
