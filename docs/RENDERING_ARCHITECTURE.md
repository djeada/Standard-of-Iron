# Rendering and animation

Watch the commander turn in the saddle. The rider and horse are separate
entities, the camera follows the rider, and the horse's back rises and falls
with its stride. If the three draw from different instants, the rider slips
across the saddle even when the frame rate is high.

Following that movement from the [simulation](ARCHITECTURE.md) to the screen
explains two decisions in the renderer. It works on a copy of the battlefield,
and it samples the motion of the camera and commander together.

## The renderer draws a published moment

Two sets of data cross from the simulation thread to the render thread.

[World::publish_render_snapshot()](../game/core/world.cpp) copies the
components needed for rendering and builds separate lists of units, buildings
and other renderable entities. It can reuse a stable entity if its render
signature still matches the copy in the chosen buffer. A change to the world's
content epoch invalidates those signatures, which matters when a save replaces
a match.

The [world](../game/core/world.h) has three snapshot buffers. The writer
skips both the currently published buffer and any buffer still held by a
reader. If all three are busy, it increments `skipped_publications` and
leaves the previous snapshot available. A slow reader can therefore see an
older view without stalling the simulation or seeing a half-written entity.

[GameEngine::update_presentation()](../app/core/game_engine.cpp) publishes a
separate [PresentationFrame](../app/core/presentation_frame.h). It carries
the camera, motion history, lighting, fog, weather, selection and order
markers. The renderer reads this frame as a whole. A new range indicator,
for example, belongs with `attack_range_rings` here. A direct call from a
simulation tick could change the rings halfway through drawing.

### QSG render-thread stages

Qt Quick calls [GLView::GLRenderer::render()](../ui/gl_view.cpp) on its
scene-graph thread with the OpenGL context current. During normal play the
thread waits for frame pacing and outstanding GPU work before sampling the
latest view. Waiting afterwards would leave a completed picture growing stale.

1. `GameEngine::render()` loads the latest presentation frame. If none exists,
   it returns. Otherwise the [battlefield presenter](../app/core/battlefield_presenter.cpp)
   applies the camera, lighting and selection for this frame.
2. [Renderer::render_frame()](../render/scene/scene_renderer.cpp) runs the
   [submission passes](../render/scene/world_frame.cpp) for terrain, world
   and overlays in that order. The game or the Arena supplies the terrain
   and overlay callbacks.
3. In the world pass, [Renderer::render_world()](../render/scene/scene_walk.cpp)
   acquires the render snapshot. If it cannot get one, it skips the world
   pass. It applies the presented commander's pose, seats riders, collects
   visible entities and submits typed draw commands.
4. `Renderer::end_frame()` swaps the queue being filled with the one to
   execute. The [draw queue](../render/frame/draw_queue.cpp) sorts compact
   entries and groups compatible commands. On OpenGL,
   [`Backend::execute`](../render/backend/backend.cpp) runs the batches.

Submission order and GPU draw order serve different purposes. For example,
the terrain callback runs first, but the backend can draw opaque buildings
early so their depth prevents shading the ground behind them. Opaque meshes
are grouped by shader, mesh, texture and material ID. Blended meshes and
draw parts follow them in one back-to-front sequence. The queue projects the
origin of each model onto the camera's forward direction. Equal depths keep
submission order, and only adjacent compatible meshes can share a draw.

When partial rendering is enabled, the backend may defer a trailing run of
low-priority batches. The queue finds that run once, checking every command
in each trailing batch so that a critical instance is never skipped.

The [backend interface](../render/frame/i_render_backend.h) also supports
`SoftwareBackend`. With `--force-software` the CPU rasterises the battlefield
and `GLView` uploads the resulting image for display. The Qt Quick view still
uses a graphics context.

### Why the picture does not shake

The [simulation step](../game/core/simulation_timing.h) is 1/60 of a second.
At 120 frames per second, displaying only the latest tick would often show
the same position twice, then jump to the next one.

[MotionTrack](../app/core/motion_track.h) keeps eight samples of the camera,
animation clock and commander. In live play, `PresentationDelay` allows one
tick period, recent processing time and a small margin for arrival. At that
slightly earlier instant the [sampler](../app/core/motion_track.cpp) can
usually interpolate between two known positions. If a tick arrives late,
it extrapolates for up to 17 ms. A camera cut clears the history so the
player never sees an unintended flight across the map.

Now the horse and rider can agree on the same instant.
[seat_riders()](../render/entity/rider_seats.cpp) positions the mount under
the displayed rider on the render copy. For a horse it computes the saddle
frame from the animated gait and records the angle between the mount and
the rider. For an elephant it uses the floor of the howdah. The rider's
`RiderSeatComponent` gives the animation code a moving frame of reference
while the simulation keeps its own transforms.

[Horse motion](../render/creature/horse/horse_motion.cpp) keeps a stride
clock for each mount. The visible gait sets its cadence from the first
step. A rider can attack or recover while the horse keeps walking,
galloping or jumping. The headbutt clip is for a standing horse. At a
distance the mounted renderer still submits both bodies and keeps the
horse on the same pair of poses used to position the saddle.

On the Senate steps and the raised floor of Byrsa Palace, the horse and
rider share the same support height. The simulation samples the tread
under the horse's centre. After fitting the animated hooves to terrain,
[pose_saddle_horse()](../render/entity/saddle_horse_renderer.cpp) restores
the height of the step or floor above it. A dismounted horse keeps that
height too. Only the gap between the hooves and their support counts as
airborne clearance.

## How the code is layered

A new building starts as a description of parts and materials in
`render/entity/`. The asset tools turn that description into geometry.
During a match the scene submits the building through `FrameSubmitter`.
Only the backend needs to know which buffers and shaders will draw it.

Within `render/`, [the layer check](../scripts/check-render-layers.py)
keeps includes pointing to the same or a lower layer. From the bottom up,
the layers are `math`, `profiling` and `software` together, then `geom`,
`gl`, `frame`, `cache`, `backend`, `ground`, `creature`, `equipment`,
`entity`, `overlay` and `scene`.

Only `gl` and `backend` own OpenGL code within that tree. The scene obtains
an implementation through the backend factory. Building authoring code
cannot depend on a draw context, a submitter or the scene, so the baker can
run it independently. [The frame-lock check](../scripts/check-frame-lock.py)
guards access to simulation and renderer state across threads.

## Reusing compiled shaders on Linux

The game and Arena set the NVIDIA OpenGL shader cache directory to
`$XDG_CACHE_HOME/standard_of_iron` (normally `~/.cache/standard_of_iron`)
before Qt creates a context. This keeps other applications from evicting
the game's shaders. The driver owns the files and decides when to compile
them again. Expect a cold run after a driver change.

Set `__GL_SHADER_DISK_CACHE_PATH` to choose another directory, or
`__GL_SHADER_DISK_CACHE=0` to disable the cache. An existing setting wins.
The [performance harness](../scripts/perf/README.md) already supplies a
separate cache for controlled runs. Measure the first launch and repeat
launches separately.

## Capturing offline frames

Arena initializes promo and matchup captures at their requested quality
(Ultra by default). This avoids compiling a second set of shaders as the
first scenario loads. Consecutive fixed-step promo frames reuse the
widget's GL context and rebind its framebuffer. If Qt has switched
contexts, Arena makes the widget current again.

The game's `--film` recorder compresses PNGs on a private pool of three to
eight workers, depending on the available CPU threads. At most nine frames
are queued or being encoded at once. The recorder waits for the last write
before reporting success. An image write failure returns exit code 21,
including when it occurs on the final frame.

## Graphics presets

The defaults in [graphics_settings.h](../render/frame/graphics_settings.h)
control the cost of drawing the scene. Grass density changes the number of
blades on screen. It has no effect on cover, terrain height or movement.

| Setting                        | Low     | Medium     | High       | Ultra      |
| ------------------------------ | ------- | ---------- | ---------- | ---------- |
| 3D scale                       | 2/3     | 1          | 1          | 1          |
| 3D pixel budget                | 518,400 | 2,100,000  | Uncapped   | Uncapped   |
| Maximum mesh error             | 1 px    | 0.5 px     | 0.36 px    | 0.36 px    |
| Creature distance limit        | 120 m   | 200 m      | Off        | Off        |
| Sun shadow cascades            | Off     | 2 at 1024² | 4 at 4096² | 4 at 4096² |
| Sun shadow distance            | Off     | 50 m       | 200 m      | 200 m      |
| Rigged casters per cascade     | —       | 100        | 160        | 240        |
| Bloom, ambient occlusion, FXAA | Off     | On         | On         | On         |
| God rays                       | Off     | Off        | On         | On         |
| Weather particles              | 15%     | 60%        | 100%       | 100%       |
| Grass density                  | 25%     | 65%        | 100%       | 100%       |

`scaled_render_extent()` applies the scale to each dimension, then reduces
both dimensions together if the result exceeds the pixel budget. On Low
a 1280 × 720 window gets an 853 × 480 battlefield. Both 1920 × 1080 and
3840 × 2160 reach the 960 × 540 limit at that aspect ratio. HUD text stays
at native resolution. The [graphics tests](../tests/render/graphics_lighting_settings_test.cpp)
cover these cases.

Players can override render scale, shadows, grass density and post-processing.
A custom scale clears the preset's pixel cap. Check the active profile before
investigating an unexpected framebuffer size. Low targets OpenGL 3.3, with
capability checks for newer features such as indirect drawing and persistent
buffers.

## As much detail as the screen can show

The rivets on a shield are visible from the saddle. From an overhead view
a whole soldier may occupy only a few dozen pixels. The renderer chooses
geometry by estimating how far a simplified surface would move on screen.

[DetailView](../render/geom/detail_view.h) converts the pixel allowance to
model units using focal length, distance to the nearest point of the bounding
sphere and model scale. With a 1,000-pixel focal length, half a pixel allows
a 5 mm error at 10 m and 5 cm at 100 m for a model at its original scale.
Double the model's scale and the allowed error in model units halves.
[DetailLevels::within()](../render/geom/detail_levels.h) chooses the coarsest
mesh within that allowance. The [detail tests](../tests/render/detail_levels_test.cpp)
work through the numbers. Shadow maps use a fixed allowance per texel.

The baker produces [rigid meshes](../render/geom/detail_build.h) for houses,
trees and props. For [rigged geometry](../render/geom/rigged_detail.h), it
measures the error across several very different poses. A
[distant figure](../render/geom/far_figure.h) combines the body and its
equipment. It can omit skin under armour only where the armour covers it
in all sampled poses. Close enough to see the difference, the renderer
switches back to separate parts.

The mesh packs under `assets/meshes/` use `.smpk` for static geometry and
`.rmpk` for rigged geometry. Levels share packed vertex positions. Slight
overlaps at building joints also help prevent gaps where two adjacent parts
simplify differently.

## Drawing an army

Most of the work for one soldier needs nothing from the others, so a few helper
threads share it ([prepare_worker_pool.h](../render/scene/prepare_worker_pool.h)).
They choose his animation, look up his clips and put his feet on the ground
(`CreaturePipeline::place_requests()`). The render thread then submits everyone in
order, because meshes and poses are shared among them. Poses that blend several
clips are worked out by the helpers while the rest of the frame is collected, and
`Renderer::end_frame()` waits for the last of them.

One rigged creature command describes a body and its equipment.
[CreatureFrame::gather()](../render/backend/creature_frame.cpp) collects
those commands, packs the per-instance data into pages and chooses a detail
level for each mesh. It groups instances by mesh, level, bone count and
compatible palette storage. Each group occupies a contiguous part of the
instance list.

The main view and the shadow cascades can use different meshes for the same
soldier while referring to the same pose. The
[creature pipeline](../render/backend/creature_pipeline.cpp) uploads the
pages and instance list through `FrameStream` so successive batches can
reuse the data without rewriting a buffer between draws.

A thousand men a side bring tens of thousands of bones, so a frame sends as
little as it can:

- A bone travels as a turn and a move of eight bytes each
  ([packed_pose.h](../render/geom/packed_pose.h)), and the vertex shader
  builds its matrix. This works because no bone is ever sheared or stretched.
- Nobody changes clothes, so the colours of everyone seen lately stay on the
  graphics card ([kept_colors.h](../render/backend/kept_colors.h)).
- A soldier far enough away keeps his pose for a second frame, and the shader
  reads it from the buffer of the frame before. The two halves of an army take
  turns, so every frame has as much work as the next
  ([deferred_poses.h](../render/creature/pipeline/deferred_poses.h)). He may
  keep it only while nobody could see the difference at his distance.

## The ground

Each terrain quad splits along a fixed diagonal. Feet, wheels, buildings,
the camera and mouse picking use `sample_triangulated_height` to sample
the triangles the player sees. Bilinear interpolation across all four corners
would give a different height on a twisted quad. A unit could float above a
slope even if every corner of the height field were correct.

The terrain shader varies grass colour over hundreds of metres. From the
play camera a meadow is a painted layer of clumps, `k_surface_meadow`, laid
twice at different angles and sizes to hide the repeat. The height of a clump
also decides where grass gives way to soil, rock and dirt roads, so those edges
are ragged. Up close, overlapping fans of blades darken towards the roots. Steep rock uses
triplanar projection with strata and undercuts. Each map bakes a noise atlas
and micro-detail texture at load time. If that fails, a second shader
variant generates noise procedurally.

No other surface costs as much to paint, and in a city most of it lies under
streets. Where a road is in view, `Backend::draw_ground()` first writes only
the depth of the ground. The road then marks in the stencil buffer where it
hides everything below, and the ground is painted around those marks.
`include/road_edge.glsl` says how far in the ragged edge of a road can reach.
The solid part begins behind that, so a wider edge has to raise the limit too.

The commander's view has a sky with clouds that light passes through
(`sky_box_clouds.frag`). They are soft, so they are painted at a third of the
size, and only where the depth buffer still shows open sky.

Grass, flowers, trees, stones and ore share a scatter pipeline. A seeded
generator places instances in clusters. A synchronisation step updates
instance buffers when the map or props change. Each frame submits those
buffers for drawing. If a tree appears twice after harvesting, check which
prop revision triggered a rebuild before changing the generator.

Trees and undergrowth are modelled leaf by leaf. The scene has one sample
per pixel, so leaves cut out of a picture would shimmer at their edges.
[FoliageBuilder](../render/geom/props/foliage_builder.h) makes limbs, sprays
of needles, tufts and single blades. [tree_mesh.cpp](../render/geom/props/tree_mesh.cpp)
and [plant_mesh.cpp](../render/geom/props/plant_mesh.cpp) arrange them into
firs, olives, ferns and the rest. Each corner records which spray it belongs
to, how far along the spray it lies and how open that place is to the sky. A
leaf beside the trunk is therefore darker than one at the edge of the crown.
A species' shader holds its colours. `include/foliage_surface.glsl` adds
sunlight, snow and the blight of a cursed shrine for all of them. On firs,
cypresses and olives it also splits each twig into leaflets or needles when
the camera is close. They close up again before they get finer than a pixel.

To add a kind of undergrowth, extend `PlantKind`, shape it in
`build_plant_mesh()` and give it a height and a place to grow in
[plant_scatter.cpp](../render/ground/scatter/plant_scatter.cpp). Plants of
one kind are kept side by side, because neighbours with the same model
become a single draw.

Water colour and foam vary with distance to the shore. Drifting noise
breaks up fog over low ground. Materials share sun direction, sky light,
ground bounce and exposure from `scene/environment_lighting.h`. Building
walls darken and warm near the soil.

The backend takes one camera snapshot before planning shadows.
[FrameData](../assets/shaders/include/frame_data.glsl) carries the current
pass matrix and depth parameters. For perspective views, world shaders
derive clip depth from clip `w` to preserve small gaps between surfaces
far from the map origin. Light and orthographic projections keep their
original depth. The camera block is restored before the colour passes.
[post_depth.glsl](../assets/shaders/include/post_depth.glsl) gives the
post-processing passes the same rules for distance and the clear depth.

[PostProcessPipeline](../render/backend/post_process_pipeline.h) turns the
single-sample HDR image into the picture on screen:

1. `post_occlusion.frag` works at half size from the depth buffer. It measures
   how much of the sky is hidden from each point, over a reach that grows with
   the distance to the camera. `post_distance.frag` has turned the depth into
   metres before that, and `post_occlusion_soften.frag` smooths the result
   without crossing edges.
2. Bright areas pass through five ever smaller images and back up again
   (`post_bloom_down.frag`, `post_bloom_up.frag`), which gives a wide, soft glow.
3. `post_composite.frag` applies the shade, glow and god rays. It then calls
   `include/tonemap.glsl` for contrast and colour, including the olive cast of
   greens and the cool blue of moonlight, and applies display gamma last.
   `soi_fresco` there sets the look of the game: red, purple, blue and bronze
   come out strongest, because soldiers, banners and awnings wear them, while
   straw, sand and grass hold back. Change the balance of the whole picture
   there and not in the shader of one surface.
4. FXAA follows on presets that enable it.

## Fog of war

A scout leaves a wood. An enemy fells a tree there. Until the scout returns,
the player should still see the tree and be able to point at its remembered
location. A disappearing gather highlight would reveal the enemy's work
even if the tree were drawn correctly.

[RememberedWorldProps](../game/map/remembered_world_props.cpp) compares
prop IDs when the live list changes. It keeps removed harvestable props and
magic shrines that disappeared outside sight, and hides new props placed
there. On a visibility change it drops the remembered entries for places
the player can see again. A map change clears that memory.

The fog hides the enemy and leaves the country in view. Terrain, vegetation,
ruins and resources are drawn everywhere, and players can send workers to a
resource before anyone has scouted it. Enemy troops show only in sight.
Enemy buildings, tents and carts show once their ground has been explored.

Land nobody has scouted is greyed out, and explored land outside current sight
is dimmed. Every shader takes both from `include/visibility_mask.glsl`, which
also makes the border soft and uneven. Sampling the mask any other way leaves a
seam where two materials meet.

At the start of a match most of a map is grey, so grey land has to be cheap. Its
ground is `plain_ground()` in `terrain_chunk.frag`, the same one that Low draws
everywhere. No blades of grass stand on it. Its trees, rocks and ruins may be
drawn a little coarser than others at that distance, and throw their shadows
from much coarser versions (`lies_unscouted()`). A pixel of the ground may skip the
full painting only where its neighbours skip it too, because the graphics card
compares neighbours to choose how sharp a texture is.

Strongholds show through the fog on the minimap, where players can
follow changes in territorial control.

## Bodies and animation

### Baked at build time

`tools/bpat_baker` samples clips for humanoids, horses, elephants and
wildlife. Each [bone-palette animation texture](../animation/bpat/bpat_format.h)
(BPAT) stores a skinning matrix per bone per frame. A clip has five timing
markers for anticipation, release, contact, recovery and safe exit. The
format also records foot and sole heights, sockets for attachments, a bind
pose and the parent of each bone.

The [reader](../animation/bpat/bpat_reader.cpp) rejects unsupported versions,
out-of-range names and skeletons outside the range of 1 to 64 bones. Parents
must precede their children. These checks let playback follow the hierarchy
in order and use precomputed foot heights for grounding.

Horse and elephant models come from skinned `.cmesh` packages. The horse
has authored actions. The elephant's lateral walking sequence is generated
at bake time. Both use animated attachment frames so a saddle or howdah
follows the movement of the animal's back.

### Each frame at runtime

For a humanoid, [resolve_pose()](../render/creature/pose_intent.cpp)
combines locomotion, action and stance. A spearman standing under a hold
order can still be in the middle of a thrust. For a non-casting attack
during hold, the resolver selects the melee or ranged attack state while
preserving the underlying order.

[Playback](../render/creature/humanoid/pipeline/humanoid_playback.cpp)
maps that state to a clip and uses its normalised phase to choose frames
and blend weights. The OpenGL vertex shader uses the resulting bone palette
to deform the body. Hands, saddles and equipment follow their attachment
points as the pose changes.

### Making it look alive

Walk and run timing follow the speed of the displayed soldier. This matters
when a formation slows for a narrow gate and the order still says to run.
The [gait clock](../animation/locomotion_manifest.cpp) integrates cadence
in cycles per second over each frame. Reading the same instant again leaves
the stride in the same place. During a stop, the last stride keeps its
direction and pace as it fades into idle.

[Clip selection](../animation/selection_manifest.cpp) keeps the two strongest
poses for a whole-body blend. An attack can leave the legs free to move.
The [leg overlay](../render/creature/pipeline/creature_palette_blend.cpp)
then blends forward and sideways steps at each pace before mixing walk and
run. The feet and ground height use the same phase and weights throughout
the turn. The weapon stays on the attack clock.

When a hit interrupts a transition, the next blend starts from the mix
already visible on screen. A looping stride can cross the end of its clip
in either direction. A one-shot reaction that returns to the start begins
a new gesture.

Both detail levels read the same breathing clock. [Idle gestures](../animation/ambient_pose_manifest.cpp)
use time left in the clip to fade out. A frame crossing the end of a
gesture spends its remaining time on the next cooldown.

Horses, elephants and wildlife share [ClipFade](../animation/transition_manifest.h).
A change back to the previous gait swaps the two pose weights. Wildlife
advances each stride by the ground covered, accounting for the animal's
size. An [elephant's platform](../render/creature/elephant/elephant_motion.cpp)
follows both back poses throughout a change of gait or a stomp. A distant
elephant carrying a platform retains both clips so the rider, floor and
body stay together.

Weapon choice changes the attack clip. Its contact marker aligns the strike
with the [combat system](COMBAT_SYSTEM.md). A killing blow chooses a fall
direction. The body then stays in world space while the surviving formation
moves away. Settled bodies sink after a delay, with the oldest going first
when the scene reaches its limit.

## Buildings and nations

Each nation describes its buildings in C++ under
`render/entity/nations/<nation>/`. The [archetype catalogue](../render/entity/building_archetype_catalog.cpp)
connects these descriptions to the baker, which combines primitive parts
into meshes. A fixed geometric tolerance gives a small rivet few triangles
and a large dome many.

Rome uses red tile, ochre walls, pediments and square merlons. Carthage uses
whitewash over basalt, flat roofs, painted bands and rounded merlons.
The same battlements appear on walls, gates, towers and barracks. From
above, a Roman street grid gathers around a forum and Punic houses form
dense lanes. At street level the doors, sills and market stalls become
visible. On troops, the owner's dye affects cloth and shield faces while
metal and leather retain their material colours.

Statues, graves, ruins and fallen trees use a separate sculpting step.
`tools/prop_baker` combines and cuts solids, triangulates the result and
records material and sky exposure for dirt, moss and worn edges. It writes
`props.smpk` during the build. To add a prop, give it an ID and name in
[sculpted_props.h](../render/geom/props/sculpted_props.h), implement its
shape under `render/geom/sculpt/`, add a case to
[workshop.cpp](../render/geom/sculpt/workshop.cpp) and load the baked mesh
with `upload_sculpted_prop()`.

A map can place a statue without naming its subject.
[cast_statues()](../render/ground/scatter/statue_casting.h) matches pairs
at gates, varies neighbours along streets and turns an unoriented statue
towards the nearest road in quarter turns. Roman sites may show Minerva
or the she-wolf, Punic sites Tanit or a war elephant. Use `biome.heritage`
to distinguish the local culture from the army occupying the map.

## Shadows and light sources

The camera frustum is split into cascades for sunlight. Each cascade has
its own range, detail threshold and limit on rigged shadow casters.
`CreatureFrame::add_shadow_cascade()` filters objects by distance and
favours nearer casters when the limit is exceeded. A soldier can be present
in the main view even when a cascade omits its shadow.

Static buildings keep hidden casters in the CPU batch. Colour draws upload
only visible rows. Each shadow cascade selects casters separately and
accounts for the lowest terrain that could receive a downhill shadow.
When the cascade can reuse a cached map, it checks the caster transforms
and geometry before packing any instance data. A redraw needs just the
three affine columns, 48 bytes per building instead of the full 128.
Failed ground or building submissions leave the layer invalid for retry.

The two distant cascades take turns: a map that was drawn in the last frame may
rest in this one, as long as it still covers what the camera sees and is not
older than `k_shadow_longest_rest_s`.

Contact shadows have a separate budget, including on Low where directional
shadows are off. Horses and elephants can use a round contact shadow beyond
the reach of their sun shadows. Fire and torch lights fade with distance,
and Low limits the number evaluated per pixel. The ground is divided into squares
that know which of these lights reach them
([local_lighting.h](../render/frame/local_lighting.h)), so a pixel only asks those
nearby.

## The minimap

The [map generator](../game/render_bridge/minimap/minimap_generator.cpp)
paints terrain, roads, water and landmarks once. Fog, ownership and marker
layers can change independently. QML draws animated alerts, destinations
and capture arcs. Keeping a settlement's location in the base and its
owner in a separate layer allows a capture to change its colour without
repainting the landscape.

For a displaced marker, check the units at the projection boundary.
[MinimapProjection::to_pixel()](../game/render_bridge/minimap/minimap_projection.h)
accepts world coordinates and computes the rotated bounds in world units.
[UnitLayer::world_to_pixel()](../game/render_bridge/minimap/unit_layer.cpp)
accepts a world position too, but divides it by the tile size internally.
The lower-level [projection helpers](../game/render_bridge/minimap/minimap_utils.h)
require positions and extents in matching units. The default yaw is 225°.
A map with two-metre tiles exposes double conversions that a one-metre grid
would hide.

## Finding a rendering bug

For a missing soldier, first check whether its ID reached the snapshot's
unit list. A missing `RenderableComponent` or a pending removal excludes it.
If the ID is present, follow visibility in
[scene_collect.cpp](../render/scene/scene_collect.cpp) and dispatch in
[scene_unit_submit.cpp](../render/scene/scene_unit_submit.cpp). A correct
command with incorrect pixels points further downstream to batching,
palette selection or a shader.

To investigate intermittent flashes or disappearing formation members,
run the [Arena](../tools/arena/README.md) continuity scenario from the
repository root with a Debug build. It fixes the camera, checks framebuffer
brightness and records per-soldier submissions. On a failure, compare the
first captured frame with the report's entity and culling reason.

```sh
build-debug/bin/arena_app --batch --scenario render_continuity \
  --fps 60 --seed 1337 --artifact-dir artifacts/render-continuity
```

For changes to pose or mesh selection, the [render tests](../tests/README.md)
compare fixed inputs with recorded draw data. Run them from the repository
root so the test binary can find its reference files.

```sh
QT_QPA_PLATFORM=offscreen ./build/bin/render_tests --gtest_filter='DetailView.*:DetailLevels.*:HumanoidGoldenParity.*:QuadrupedGoldenParity.*'
```

The [humanoid](../tests/render/creature/humanoid_golden_parity_test.cpp)
and [quadruped](../tests/render/creature/quadruped_golden_parity_test.cpp)
tests can also rewrite their references with
`SOI_WRITE_HUMANOID_GOLDEN=1` or `SOI_WRITE_QUADRUPED_GOLDEN=1`. Use these
only for an intentional change, inspect the diff and rerun the tests with
the variables unset.
