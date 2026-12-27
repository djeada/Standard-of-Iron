#include "render/entity/elephant_stables_renderer.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>
#include <unordered_map>

#include "animation/individuality_manifest.h"
#include "game/core/component_core.h"
#include "game/core/entity.h"
#include "render/creature/elephant/dimensions.h"
#include "render/creature/elephant/elephant_components.h"
#include "render/creature/elephant/elephant_motion.h"
#include "render/creature/elephant/elephant_renderer_base.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/entity/ambient_people.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_state.h"
#include "render/entity/building_torches.h"
#include "render/entity/civilian_actor.h"
#include "render/entity/elephant_stables_layout.h"
#include "render/entity/entity_presentation.h"
#include "render/entity/town_palette.h"
#include "render/equipment/material_palette.h"
#include "render/frame/draw_context.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/submitter.h"

namespace Render::GL {

namespace {

using namespace ElephantStables;

// Same size as the war elephant the stables recruit (troops/base.json).
constexpr float k_elephant_render_scale = 2.0F;
constexpr float k_far_metres = 150.0F;
constexpr float k_full_lod_metres = 70.0F;
constexpr float k_pi = 3.14159265F;

constexpr float k_walk_speed = 0.70F;
constexpr float k_walk_ramp_seconds = 1.8F;
constexpr float k_walk_rest_seconds = 8.0F;
constexpr int k_walk_samples = 64;
// The lap starts and ends at the front of the oval, by the gate.
constexpr float k_walk_start_angle = k_pi * 0.5F;

constexpr std::size_t k_stall = 0;
constexpr std::size_t k_trough = 1;
constexpr std::size_t k_walker = 2;
constexpr std::size_t k_elephant_count = 3;

struct WalkLoop {
  std::array<QVector3D, k_walk_samples + 1> points{};
  std::array<float, k_walk_samples + 1> distance{};
  float length{0.0F};
};

auto walk_loop() -> const WalkLoop& {
  static const WalkLoop k_loop = [] {
    WalkLoop loop;
    for (int i = 0; i <= k_walk_samples; ++i) {
      const float angle =
          k_walk_start_angle + static_cast<float>(i) / k_walk_samples * 2.0F * k_pi;
      loop.points[static_cast<std::size_t>(i)] =
          k_walk_centre + QVector3D(std::cos(angle) * k_walk_radius_x,
                                    0.0F,
                                    std::sin(angle) * k_walk_radius_z);
      if (i > 0) {
        loop.distance[static_cast<std::size_t>(i)] =
            loop.distance[static_cast<std::size_t>(i - 1)] +
            (loop.points[static_cast<std::size_t>(i)] -
             loop.points[static_cast<std::size_t>(i - 1)])
                .length();
      }
    }
    loop.length = loop.distance.back();
    return loop;
  }();
  return k_loop;
}

struct WalkPose {
  QVector3D position;
  float yaw_degrees{0.0F};
  float speed{0.0F};
};

// One lap at a walking pace with eased starts and stops, then a rest by the
// gate. Pure in time, so every frame and every client agree.
auto walker_pose(float time, float offset) -> WalkPose {
  const WalkLoop& loop = walk_loop();
  const float ramp = k_walk_ramp_seconds;
  const float walk_seconds = loop.length / k_walk_speed + ramp;
  const float cycle = walk_seconds + k_walk_rest_seconds;
  float t = std::fmod(time + offset, cycle);
  if (t < 0.0F) {
    t += cycle;
  }
  float travelled = loop.length;
  float speed = 0.0F;
  if (t < ramp) {
    travelled = 0.5F * k_walk_speed * t * t / ramp;
    speed = k_walk_speed * t / ramp;
  } else if (t < walk_seconds - ramp) {
    travelled = k_walk_speed * (t - ramp * 0.5F);
    speed = k_walk_speed;
  } else if (t < walk_seconds) {
    const float left = walk_seconds - t;
    travelled = loop.length - 0.5F * k_walk_speed * left * left / ramp;
    speed = k_walk_speed * left / ramp;
  }
  travelled = std::clamp(travelled, 0.0F, loop.length);
  const auto it =
      std::upper_bound(loop.distance.begin(), loop.distance.end(), travelled);
  const auto index = static_cast<std::size_t>(
      std::clamp<std::ptrdiff_t>(it - loop.distance.begin(), 1, k_walk_samples));
  const float segment = loop.distance[index] - loop.distance[index - 1];
  const float along =
      segment > 1e-5F ? (travelled - loop.distance[index - 1]) / segment : 0.0F;
  const QVector3D a = loop.points[index - 1];
  const QVector3D b = loop.points[index];
  const QVector3D heading = b - a;
  return {
      a + (b - a) * along, std::atan2(heading.x(), heading.z()) * 180.0F / k_pi, speed};
}

struct StableElephant {
  ElephantProfile profile{};
  Render::Creature::ElephantAnimationStateComponent state{};
  std::uint32_t seed{0};
};

struct StablesHerd {
  std::array<StableElephant, k_elephant_count> elephants{};
  float last_seen{0.0F};
  bool baked{false};
};

struct HerdHistory {
  std::unordered_map<Engine::Core::EntityID, StablesHerd> herds;
  float last_sweep{0.0F};
};

void bake_herd(StablesHerd& herd, std::uint32_t owner) {
  auto const& fabric = Nation::k_carthage_materials.cloth;
  auto const& metal = Nation::k_carthage_materials.metal;
  for (std::size_t i = 0; i < herd.elephants.size(); ++i) {
    StableElephant& elephant = herd.elephants[i];
    elephant.seed =
        ambient_hash(owner * 2654435761U + static_cast<std::uint32_t>(i) * 97U);
    elephant.profile = make_elephant_profile(elephant.seed, fabric, metal);
    elephant.state = {};
  }
  herd.baked = true;
}

auto stables_frame(const DrawContext& ctx) -> QMatrix4x4 {
  // Position and turn of the building, without its scale.
  QMatrix4x4 frame;
  const QVector3D x_axis = ctx.model.column(0).toVector3D().normalized();
  const QVector3D z_axis = ctx.model.column(2).toVector3D().normalized();
  frame.setColumn(0, QVector4D(x_axis, 0.0F));
  frame.setColumn(1, QVector4D(0.0F, 1.0F, 0.0F, 0.0F));
  frame.setColumn(2, QVector4D(z_axis, 0.0F));
  frame.setColumn(3, ctx.model.column(3));
  return frame;
}

void draw_elephant(const DrawContext& ctx,
                   ISubmitter& out,
                   const QMatrix4x4& frame,
                   StableElephant& elephant,
                   const QVector3D& local,
                   float yaw_degrees,
                   float speed,
                   Render::Creature::CreatureLOD lod) {
  static const ElephantRendererBase k_renderer(
      Render::Creature::Pipeline::UnitVisualSpec{
          .debug_name = "elephant/stables",
          .kind = Render::Creature::Pipeline::CreatureKind::Elephant});

  DrawContext draft = ctx;
  draft.entity = nullptr;
  draft.has_seed_override = true;
  draft.seed_override = elephant.seed;
  draft.selected = false;
  draft.hovered = false;
  draft.model = frame;
  draft.model.translate(local);
  draft.model.rotate(yaw_degrees, 0.0F, 1.0F, 0.0F);
  draft.model.scale(k_elephant_render_scale);

  AnimationInputs anim;
  anim.time = ctx.animation_time;
  const bool walking = speed > 0.05F;
  anim.movement_state = walking ? Render::Creature::MovementAnimationState::Walk
                                : Render::Creature::MovementAnimationState::Idle;
  anim.visual_movement.movement_state = anim.movement_state;
  anim.visual_movement.speed_hint = walking ? speed : 0.0F;

  const QVector3D forward = draft.model.column(2).toVector3D();
  const float world_yaw = std::atan2(forward.x(), forward.z()) * 180.0F / k_pi;
  const auto motion = evaluate_elephant_motion(
      elephant.profile,
      anim,
      &elephant.state,
      k_elephant_render_scale,
      Animation::resolve_soldier_individuality({.soldier_seed = elephant.seed}),
      world_yaw);
  k_renderer.render_unharnessed(
      draft, anim, elephant.profile, motion, elephant.state, out, lod);
}

void submit_stables_elephants(const DrawContext& ctx,
                              ISubmitter& out,
                              BuildingState state,
                              StablesHerd& herd) {
  if (state == BuildingState::Destroyed || ctx.template_prewarm ||
      ctx.distance_sq > k_far_metres * k_far_metres) {
    return;
  }
  const QVector3D centre = ctx.model.column(3).toVector3D();
  const auto* fog = ctx.submission_visibility != nullptr
                        ? ctx.submission_visibility->snapshot()
                        : nullptr;
  if (ctx.submission_fog_mode != SubmissionFogMode::Ignore && fog != nullptr &&
      fog->initialized && !fog->is_visible_world(centre.x(), centre.z())) {
    return;
  }
  const auto owner = static_cast<std::uint32_t>(ctx.entity->get_id());
  if (!herd.baked) {
    bake_herd(herd, owner);
  }
  const auto lod = ctx.distance_sq < k_full_lod_metres * k_full_lod_metres
                       ? Render::Creature::CreatureLOD::Full
                       : Render::Creature::CreatureLOD::Minimal;
  const QMatrix4x4 frame = stables_frame(ctx);
  const float time = ctx.animation_time;
  const float jitter = static_cast<float>(owner % 97U);

  draw_elephant(ctx,
                out,
                frame,
                herd.elephants[k_stall],
                k_stall_elephant,
                k_stall_elephant_yaw + 3.0F * std::sin(time * 0.21F + jitter),
                0.0F,
                lod);
  draw_elephant(ctx,
                out,
                frame,
                herd.elephants[k_trough],
                k_trough_elephant,
                k_trough_elephant_yaw + 5.0F * std::sin(time * 0.17F + jitter * 0.5F),
                0.0F,
                lod);
  const WalkPose walk = walker_pose(time, jitter * 1.7F);
  draw_elephant(ctx,
                out,
                frame,
                herd.elephants[k_walker],
                walk.position,
                walk.yaw_degrees,
                walk.speed,
                lod);
}

// Stable hands: a mahout drilling the walked elephant from the middle of the
// ring, a groom scrubbing the drinking elephant, a porter carrying fodder to it,
// a driver waiting on the mounting steps and a gate warden.
const std::array<QVector3D, 1> k_mahout_spot{k_walk_centre};
const std::array<QVector3D, 1> k_groom_spot{QVector3D(4.30F, 0.0F, 1.75F)};
const std::array<QVector3D, 3> k_porter_route{QVector3D(3.55F, 0.0F, 3.90F),
                                              QVector3D(2.55F, 0.0F, 3.05F),
                                              QVector3D(2.45F, 0.0F, 1.35F)};
const std::array<QVector3D, 1> k_warden_spot{
    QVector3D(2.35F, 0.0F, k_yard_front_z + 0.67F)};
const std::array<QVector3D, 1> k_driver_spot{
    QVector3D((k_steps_x0 + k_steps_x1) * 0.5F + 0.25F, 0.0F, k_steps_deck_z1 - 0.25F)};

const std::array<AmbientPerson, 5> k_stable_hands{{
    {.role = AmbientRole::Stand,
     .route = k_mahout_spot,
     .facing = k_walk_centre + QVector3D(0.0F, 0.0F, 3.0F)},
    {.role = AmbientRole::Weave,
     .route = k_groom_spot,
     .facing = QVector3D(4.30F, 0.0F, 0.3F)},
    {.role = AmbientRole::Porter,
     .route = k_porter_route,
     .facing = k_trough_elephant,
     .linger = AmbientRole::Stand},
    {.role = AmbientRole::Stand,
     .route = k_warden_spot,
     .facing = QVector3D(2.35F, 0.0F, 12.0F)},
    {.role = AmbientRole::Stand, .route = k_driver_spot, .facing = k_walk_centre},
}};

const std::array<WalkSurface, 1> k_surfaces{{
    {.min_x = k_steps_x0,
     .max_x = k_steps_x1,
     .min_z = k_steps_deck_z0,
     .max_z = k_steps_deck_z1,
     .top = Lot::k_steps.top},
}};

const std::array<TorchMount, 4> k_torches{{
    {.at = QVector3D(k_pier_x[0], 2.05F, k_hall_front_z + 0.12F), .soul = true},
    {.at = QVector3D(k_pier_x[1], 2.05F, k_hall_front_z + 0.12F), .soul = true},
    {.at = QVector3D(k_pier_x[2], 2.05F, k_hall_front_z + 0.12F), .soul = true},
    {.at = QVector3D(k_pier_x[3], 2.05F, k_hall_front_z + 0.12F), .soul = true},
}};

void register_stables(EntityRendererRegistry& registry, std::string_view nation_slug) {
  auto history = std::make_shared<HerdHistory>();
  const BuildingSelectionStyle selection{k_selection_scale.x(), k_selection_scale.z()};
  register_building_renderer(
      registry,
      nation_slug,
      "elephant_stables",
      [history, selection, set = static_cast<const BuildingArchetypeSet*>(nullptr)](
          const DrawContext& ctx,
          const EntityPresentation& presentation,
          ISubmitter& out) mutable {
        if (ctx.entity == nullptr) {
          return;
        }
        if (set == nullptr) {
          set = &building_archetype_set("carthage_elephant_stables");
        }
        const BuildingState state = presented_building_state(presentation, ctx);
        submit_building_instance(
            out,
            ctx,
            set->for_state(state),
            carthage_town_palette(Render::entity_color(*ctx.entity),
                                  static_cast<std::uint32_t>(ctx.entity->get_id()),
                                  state));
        if (state != BuildingState::Destroyed) {
          submit_building_torches(ctx, out, k_torches);
        }

        if (ctx.animation_time < history->last_sweep) {
          history->herds.clear();
          history->last_sweep = ctx.animation_time;
        }
        if (ctx.animation_time - history->last_sweep > 10.0F) {
          std::erase_if(history->herds, [&ctx](const auto& item) {
            return ctx.animation_time - item.second.last_seen > 30.0F;
          });
          history->last_sweep = ctx.animation_time;
        }
        StablesHerd transient;
        StablesHerd& herd = should_persist_animation_state(ctx)
                                ? history->herds[ctx.entity->get_id()]
                                : transient;
        herd.last_seen = ctx.animation_time;
        submit_stables_elephants(ctx, out, state, herd);
        submit_ambient_people(
            ctx, out, true, k_stable_hands, k_surfaces, "elephant_stables");
        draw_building_selection_overlay(out, ctx, selection);
      });
}

} // namespace

void register_elephant_stables_renderers(EntityRendererRegistry& registry) {
  register_stables(registry, "carthage");
  register_stables(registry, "roman");
}

} // namespace Render::GL
