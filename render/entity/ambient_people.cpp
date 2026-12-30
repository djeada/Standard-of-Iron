#include "render/entity/ambient_people.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <ranges>
#include <string_view>

#include "animation/clip_manifest.h"
#include "animation/showcase_pose_manifest.h"
#include "game/core/component_core.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/units/building_body.h"
#include "game/units/landmark_walk.h"
#include "render/entity/ambient_visibility.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_state.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/civilian_actor.h"
#include "render/entity/home_activity.h"
#include "render/entity/registry.h"

namespace Render::GL {
namespace {

constexpr float k_pi = 3.14159265F;
constexpr float k_walk_speed = 0.55F;
constexpr float k_metres_per_cycle = 0.66F;
constexpr float k_far_metres = 120.0F;
constexpr float k_min_pixels = 26.0F;
constexpr std::size_t k_max_route = 20;
constexpr float k_fall_stagger_seconds = 0.9F;
constexpr float k_fall_seconds = 1.1F;
constexpr float k_fall_drop_seconds = 0.7F;
constexpr float k_body_linger_seconds = 16.0F;
constexpr float k_body_sink_seconds = 3.0F;
constexpr float k_body_sink_depth = 0.55F;
constexpr std::array<std::uint16_t, 3> k_fall_clips{
    Animation::k_humanoid_die_infantry_clip,
    Animation::k_humanoid_die_infantry_side_clip,
    Animation::k_humanoid_die_infantry_face_clip};

auto roll(std::uint32_t seed, std::uint32_t salt) -> float {
  return static_cast<float>(ambient_hash(seed ^ (salt * 0x9e3779b9U)) & 0xffffU) /
         65536.0F;
}

auto yaw_of(const QVector3D& direction) -> float {
  if ((direction.x() * direction.x()) + (direction.z() * direction.z()) < 1e-8F) {
    return 0.0F;
  }
  return std::atan2(direction.x(), direction.z()) * 180.0F / k_pi;
}

auto fract(float value) -> float {
  return value - std::floor(value);
}

struct Pose {
  QVector3D position;
  float yaw{0.0F};
  std::uint16_t clip{Animation::k_humanoid_idle_clip};
  float phase{0.0F};
  bool dwelling{false};
  float dwell_time{0.0F};
  float dwell_left{0.0F};
  std::uint16_t blend_clip{0xFFFFU};
  float blend_phase{0.0F};
  float blend_weight{0.0F};
  std::uint16_t overlay_clip{0xFFFFU};
  float overlay_phase{0.0F};
  float overlay_weight{1.0F};
};

constexpr float k_idle_cycle_seconds = 8.0F;
constexpr float k_ramp_fraction = 0.16F;
constexpr float k_turn_metres = 0.30F;
constexpr float k_turn_seconds = 0.55F;
constexpr float k_blend_seconds = 0.30F;

auto smooth(float t) -> float {
  const float c = std::clamp(t, 0.0F, 1.0F);
  return c * c * (3.0F - 2.0F * c);
}

auto lerp_yaw(float from, float to, float t) -> float {
  const float delta = std::remainder(to - from, 360.0F);
  return from + delta * std::clamp(t, 0.0F, 1.0F);
}

auto eased_travel(float s) -> float {
  const float r = k_ramp_fraction;
  const float v = 1.0F / (1.0F - r);
  if (s < r) {
    return 0.5F * v * s * s / r;
  }
  if (s > 1.0F - r) {
    const float left = 1.0F - s;
    return 1.0F - (0.5F * v * left * left / r);
  }
  return 0.5F * v * r + v * (s - r);
}

auto walk_route(const std::array<QVector3D, k_max_route>& points,
                std::size_t count,
                const QVector3D& facing,
                float time,
                std::uint32_t seed,
                bool porter) -> Pose {
  std::array<std::size_t, (k_max_route * 2) - 2> order{};
  std::size_t stops = 0;
  for (std::size_t p = 0; p < count; ++p) {
    order[stops++] = p;
  }
  for (std::size_t p = count - 2; p >= 1 && p < count; --p) {
    order[stops++] = p;
  }
  const float walk_speed =
      k_walk_speed * (porter ? 0.84F : 1.0F) * (0.92F + roll(seed, 17U) * 0.16F);
  auto leg_heading = [&](std::size_t leg) {
    QVector3D heading = points[order[(leg + 1) % stops]] - points[order[leg]];
    heading.setY(0.0F);
    return yaw_of(heading);
  };
  auto leg_time = [&](std::size_t leg) {
    const float length =
        (points[order[(leg + 1) % stops]] - points[order[leg]]).length();
    return length / (walk_speed * (1.0F - 0.5F * k_ramp_fraction * 2.0F)) + 1e-4F;
  };
  float cycle = 0.0F;
  const float far_dwell = 5.0F + roll(seed, 11U) * 6.0F;
  const float near_dwell = 2.5F + roll(seed, 13U) * 4.0F;
  for (std::size_t leg = 0; leg < stops; ++leg) {
    cycle += leg_time(leg);
  }
  cycle += far_dwell + near_dwell;
  float t = std::fmod(time + roll(seed, 3U) * cycle, std::max(cycle, 0.01F));
  float walked = 0.0F;
  const std::uint16_t walk_clip = Animation::k_humanoid_walk_clip;
  auto apply_carry = [&](Pose& pose) {
    if (porter) {
      pose.overlay_clip = Animation::k_humanoid_resource_carry_clip;
      pose.overlay_phase = fract(time / 1.8F + roll(seed, 19U));
    }
  };
  for (std::size_t leg = 0; leg < stops; ++leg) {
    const QVector3D& from = points[order[leg]];
    const QVector3D& to = points[order[(leg + 1) % stops]];
    const float length = (to - from).length();
    const float seconds = leg_time(leg);
    const float heading = leg_heading(leg);
    const std::size_t started_at = order[leg];
    const bool from_dwell = started_at == 0 || started_at == count - 1;
    if (t < seconds) {
      const float travelled = eased_travel(t / seconds) * length;
      Pose pose;
      pose.position = from + (to - from) * (travelled / std::max(length, 1e-4F));
      // The final part of the dwell already turned us toward this leg.
      const float previous =
          from_dwell ? heading : leg_heading((leg + stops - 1) % stops);
      pose.yaw = lerp_yaw(previous, heading, smooth(travelled / k_turn_metres));
      pose.clip = walk_clip;
      pose.phase = fract((walked + travelled) / k_metres_per_cycle);
      if (from_dwell && t < k_blend_seconds) {
        pose.blend_clip = Animation::k_humanoid_idle_clip;
        const float previous_dwell = started_at == 0 ? near_dwell : far_dwell;
        pose.blend_phase =
            fract((previous_dwell + t) / k_idle_cycle_seconds + roll(seed, 5U));
        pose.blend_weight = 1.0F - smooth(t / k_blend_seconds);
      }
      apply_carry(pose);
      return pose;
    }
    t -= seconds;
    walked += length;
    const std::size_t arrived = order[(leg + 1) % stops];
    const bool far_end = arrived == count - 1;
    const bool near_end = arrived == 0;
    if (!far_end && !near_end) {
      continue;
    }
    const float dwell = far_end ? far_dwell : near_dwell;
    if (t < dwell) {
      Pose pose;
      pose.position = to;
      const float stand = yaw_of(facing - to);
      const float next = leg_heading((leg + 1) % stops);
      pose.yaw = lerp_yaw(heading, stand, smooth(t / k_turn_seconds));
      pose.yaw = lerp_yaw(
          pose.yaw, next, smooth((t - (dwell - k_turn_seconds)) / k_turn_seconds));
      pose.clip = Animation::k_humanoid_idle_clip;
      pose.phase = fract(t / k_idle_cycle_seconds + roll(seed, 5U));
      pose.dwelling = far_end;
      pose.dwell_time = t;
      pose.dwell_left = dwell - t;
      if (t < k_blend_seconds) {
        pose.blend_clip = walk_clip;
        pose.blend_phase = fract(walked / k_metres_per_cycle);
        pose.blend_weight = 1.0F - smooth(t / k_blend_seconds);
      }
      apply_carry(pose);
      return pose;
    }
    t -= dwell;
  }
  return Pose{points[0], 0.0F, Animation::k_humanoid_idle_clip, 0.0F};
}

// What a man in the street does about the general and his sword.
void react(Pose& pose, const StreetMood& mood, bool walking, bool on_structure) {
  if (!mood.general().has_value()) {
    return;
  }
  if (!walking) {
    pose.yaw = lerp_yaw(pose.yaw,
                        yaw_of(*mood.general() - pose.position),
                        0.8F * mood.notice(pose.position));
  }
  const float duck = 0.85F * mood.flinch(pose.position);
  if (duck > pose.blend_weight) {
    pose.blend_clip = Animation::k_humanoid_react_flinch_clip;
    pose.blend_phase = 0.35F;
    pose.blend_weight = duck;
  }
  if (!on_structure) {
    pose.position += mood.step_aside(pose.position);
  }
}

auto owner_of(const DrawContext& ctx) -> int {
  auto const* unit = ctx.entity->get_component<Engine::Core::UnitComponent>();
  return unit != nullptr ? unit->owner_id : Game::Core::NEUTRAL_OWNER_ID;
}

auto footing_of(std::string_view building_type) -> AmbientFooting {
  const auto extent = Game::Units::find_building_foundation_extent(building_type);
  if (!extent.has_value() || extent->width <= 0.0F || extent->depth <= 0.0F) {
    return {};
  }
  return {.known = true,
          .center_x = extent->offset_x,
          .center_z = extent->offset_z,
          .half_width = extent->width * 0.5F,
          .half_depth = extent->depth * 0.5F};
}

auto group_visible(const DrawContext& ctx,
                   const QVector3D& centre,
                   bool audience) -> bool {
  const auto* fog = ctx.submission_visibility->snapshot();
  return ctx.submission_fog_mode == SubmissionFogMode::Ignore || fog == nullptr ||
         !fog->initialized || fog->is_visible_world(centre.x(), centre.z()) ||
         (audience && ctx.submission_fog_mode == SubmissionFogMode::Revealed &&
          fog->is_explored_world(centre.x(), centre.z()));
}

// Each quality adds people to the same seats. Leave row zero for the fires,
// the central flight for the stairs and a wider aisle at the tunnel mouths.
struct Bench {
  int row;
  float x;
};
constexpr std::array<Bench, 16> k_benches{{
    {1, 0.96F},
    {3, -1.02F},
    {6, 1.26F},
    {10, -1.15F},
    {1, -0.96F},
    {3, 1.08F},
    {6, -1.26F},
    {12, 1.43F},
    {8, -1.43F},
    {10, 1.28F},
    {8, 1.43F},
    {12, -1.36F},
    {5, 1.08F},
    {5, -1.12F},
    {14, -1.55F},
    {14, 1.44F},
}};

auto terrace_place(Bench bench, bool mirror, std::uint32_t seed) -> QVector3D {
  // Stagger the pairs across neighbouring rows without sharing a seat.
  const int row = bench.row + (bench.row != 5 && bench.row != 14 && (seed & 1U));
  const float x = (mirror ? -bench.x : bench.x) + 0.20F * (roll(seed, 1U) - 0.5F);
  return QVector3D(x,
                   Colosseum::row_top(row),
                   Colosseum::row_front(row) + 0.5F * Colosseum::k_row_depth) /
         Game::Units::LandmarkWalk::k_scale.horizontal;
}

} // namespace

auto AmbientFooting::contains(const QVector3D& local) const -> bool {
  return known && std::abs(local.x() - center_x) <= half_width &&
         std::abs(local.z() - center_z) <= half_depth;
}

auto ambient_ground_height(const Game::Map::TerrainService* terrain,
                           const AmbientFooting& footing,
                           const QVector3D& local,
                           const QVector3D& on_plane) -> float {
  if (terrain == nullptr || !terrain->is_initialized()) {
    return on_plane.y();
  }
  const float ground =
      terrain->resolve_surface_world_y(on_plane.x(), on_plane.z(), 0.0F, on_plane.y());
  return footing.contains(local) ? std::max(ground, on_plane.y()) : ground;
}

auto doorstep_ground_height(const Game::Map::TerrainService* terrain,
                            const QVector3D& point,
                            float building_base,
                            float distance_out) -> float {
  const float street =
      terrain != nullptr && terrain->is_initialized()
          ? terrain->resolve_surface_world_y(point.x(), point.z(), 0.0F, building_base)
          : building_base;
  constexpr float k_step_run = 0.32F;
  const float above = std::max(0.0F, point.y() - street);
  return street + above * (1.0F - smooth(distance_out / k_step_run));
}

void submit_arena_spectators(const DrawContext& ctx,
                             ISubmitter& out,
                             std::uint32_t bay_seed) {
  const auto* activity = ctx.home_activity;
  if (activity == nullptr || activity->spectators_per_bay <= 0 ||
      ctx.entity == nullptr || ctx.template_prewarm ||
      ctx.submission_visibility == nullptr) {
    return;
  }
  const QVector3D centre = ctx.model.column(3).toVector3D();
  if (!group_visible(ctx, centre, true)) {
    return;
  }
  const float pixels = ctx.screen_metrics.projected_radius_px_from_distance_sq(
      ctx.distance_sq, ctx.model.column(0).toVector3D().length());
  const float visibility =
      ambient_visibility(ctx.distance_sq, k_far_metres, pixels, 9.0F);
  const auto& rig = nation_civilian_rig(false);
  if (visibility <= 0.0F || !rig.valid()) {
    return;
  }
  const auto owner = static_cast<std::uint32_t>(ctx.entity->get_id());
  const auto& mood = activity->mood;
  const float time = ctx.animation_time;
  const QVector3D focus = mood.arena_focus().value_or(QVector3D{});
  const float contact = mood.arena_cheer(focus);
  // Two sections start a chant that travels around the oval between blows.
  // Their neighbours keep the same beat, with a little delay up the tiers.
  const float angle = std::atan2(centre.x(), centre.z());
  const float chant = 1.40F * time - 2.0F * angle;
  const int count =
      std::min(activity->spectators_per_bay, static_cast<int>(k_benches.size()));
  begin_civilian_actors();
  for (int i = 0; i < count; ++i) {
    const auto seed = ambient_hash(bay_seed + static_cast<std::uint32_t>(i));
    const auto seat = terrace_place(
        k_benches[static_cast<std::size_t>(i)], (bay_seed & 1U) != 0U, seed);
    const QVector3D spot = ctx.model.map(seat);
    if (!ctx.submission_visibility->sphere_in_frustum(spot, 1.6F)) {
      continue;
    }

    const float offset = roll(seed, 2U);
    const float beat = std::sin(chant - 0.18F * seat.y() - 0.70F * offset);
    const float pump = std::sin(8.4F * time - 2.0F * angle - 2.0F * offset);
    const float wave = smooth((beat - 0.42F) / 0.58F) * (0.65F + 0.20F * pump);
    const float surge = mood.arena_surge(spot, time);
    const float weight = std::max({wave, 0.35F * contact, surge});

    // Sample just the shoulders, arms and trunk of the jump's upward reach.
    // The feet keep their idle pose on the stone as hands go overhead.
    const bool reach = seed % 5U < 3U;
    const bool sway = seed % 3U != 0U;
    using Move = Animation::HumanoidShowcaseMove;
    const auto gesture = (seed & 2U) != 0U ? Move::GesturePoint : Move::GestureOpen;
    QMatrix4x4 world;
    world.translate(spot);
    world.rotate(yaw_of(focus - spot) + 6.0F * std::sin(0.82F * time + 6.0F * offset),
                 0.0F,
                 1.0F,
                 0.0F);
    add_civilian_actor(
        ctx,
        rig,
        CivilianActor{
            .archetype = rig.idle,
            .clip = sway ? Animation::k_humanoid_idle_weave_clip
                         : Animation::k_humanoid_idle_clip,
            .phase = fract(time / ((sway ? 2.4F : 5.0F) + offset) + roll(seed, 3U)),
            .world = world,
            .owner_id = owner,
            .instance = static_cast<std::uint16_t>(40 + i),
            .seed = seed,
            .distant = true,
            .overlay_clip = reach ? Animation::k_humanoid_showcase_jump_clip
                                  : Animation::humanoid_showcase_clip(
                                        static_cast<std::uint8_t>(gesture)),
            .overlay_phase = reach ? 0.36F + 0.07F * pump : 0.45F + 0.16F * pump,
            .overlay_weight = smooth(weight - 0.18F * roll(seed, 4U)),
        });
  }
  submit_civilian_actors(out, visibility);
}

void submit_ambient_people(const DrawContext& ctx,
                           ISubmitter& out,
                           bool carthage,
                           std::span<const AmbientPerson> people,
                           std::span<const WalkSurface> surfaces,
                           std::string_view building_type) {
  auto* activity = ctx.home_activity;
  if (people.empty() || activity == nullptr || ctx.entity == nullptr ||
      ctx.template_prewarm || ctx.submission_visibility == nullptr) {
    return;
  }

  const auto state = resolve_building_state(ctx);
  const auto comes_out = [everyone = activity->actors_allowed,
                          state](const AmbientPerson& who) {
    return (everyone || who.serves) &&
           (!who.on_structure || state == BuildingState::Normal);
  };
  const auto present = std::ranges::count_if(people, comes_out);
  if (present == 0) {
    return;
  }

  float fallen_for = -1.0F;
  if (state == BuildingState::Destroyed) {
    fallen_for = building_state_transition_age(
        static_cast<std::uint32_t>(ctx.entity->get_id()), ctx.animation_time);
    if (fallen_for < 0.0F || fallen_for > k_fall_stagger_seconds +
                                              k_body_linger_seconds +
                                              k_body_sink_seconds) {
      return;
    }
  }
  const bool fallen = fallen_for >= 0.0F;
  if (ctx.distance_sq > k_far_metres * k_far_metres) {
    return;
  }
  const float scale = ctx.model.column(0).toVector3D().length();
  const float pixels =
      ctx.screen_metrics.projected_radius_px_from_distance_sq(ctx.distance_sq, scale);
  if (pixels >= 0.0F && pixels < k_min_pixels) {
    return;
  }
  const QVector3D centre = ctx.model.column(3).toVector3D();
  // Spectators are part of the grandstand. They stay when combatants enter
  // the bowl, and reveal nothing about the whereabouts of enemy troops.
  const bool audience = std::ranges::all_of(people, [](const AmbientPerson& person) {
    return person.role == AmbientRole::Spectator;
  });
  if (!group_visible(ctx, centre, audience)) {
    return;
  }
  const auto& civilian_rig = nation_civilian_rig(carthage);
  const auto& priest_rig = nation_priest_rig(carthage);
  if (!civilian_rig.valid()) {
    return;
  }

  const float visibility =
      std::min(ambient_visibility(ctx.distance_sq, k_far_metres, pixels, k_min_pixels),
               activity->people.share(ctx.distance_sq, static_cast<int>(present)));
  // A fallen house keeps its dead where they lie; a standing one takes its people in.
  const float outside =
      fallen || audience ? 1.0F : activity->mood.out_of_doors(centre, owner_of(ctx));
  if (visibility * outside <= 0.0F) {
    return;
  }

  const auto owner = static_cast<std::uint32_t>(ctx.entity->get_id());
  const float time = ctx.animation_time;
  const QMatrix4x4 to_local = ctx.model.inverted();
  const AmbientFooting footing = footing_of(building_type);
  begin_civilian_actors();
  std::uint16_t instance = 40;
  for (std::size_t i = 0; i < people.size(); ++i) {
    const AmbientPerson& person = people[i];
    if (person.route.empty() || !comes_out(person)) {
      continue;
    }
    const std::uint32_t seed =
        ambient_hash(owner * 747796405U + static_cast<std::uint32_t>(i));
    std::array<QVector3D, k_max_route> world_route{};
    const std::size_t count = std::min(person.route.size(), k_max_route);
    for (std::size_t p = 0; p < count; ++p) {
      world_route[p] = ctx.model.map(person.route[p]);
    }
    const QVector3D facing = ctx.model.map(person.facing);
    const float linger_turn =
        fallen ? 0.0F : 18.0F * std::sin(time * 0.35F + roll(seed, 7U) * 6.0F);

    const bool walks =
        (person.role == AmbientRole::Stroll || person.role == AmbientRole::Porter) &&
        count >= 2;
    const float struck_after = roll(seed, 23U) * k_fall_stagger_seconds;
    const float down_for = fallen ? fallen_for - struck_after : -1.0F;
    const float life_time =
        fallen ? time - fallen_for + std::min(fallen_for, struck_after) : time;
    Pose pose;
    AmbientRole stance = person.role;
    float stance_time = life_time;
    if (walks) {
      pose = walk_route(world_route,
                        count,
                        facing,
                        life_time,
                        seed,
                        person.role == AmbientRole::Porter);
      stance = pose.dwelling ? person.linger : AmbientRole::Stroll;
      stance_time = pose.dwell_time;
    } else {
      pose.position = world_route[0];
    }
    if (stance != AmbientRole::Stroll && stance != AmbientRole::Porter) {
      if (!walks) {
        pose.yaw = yaw_of(facing - pose.position);
      }
      switch (stance) {
      case AmbientRole::Spectator: {
        const bool waving = seed % 3U == 0U;
        if (waving) {
          pose.clip = Animation::k_humanoid_idle_weave_clip;
        }
        pose.phase = fract(stance_time / (waving ? 2.8F : k_idle_cycle_seconds) +
                           roll(seed, 1U));
        pose.yaw += 0.4F * linger_turn;
        const float cheer = activity->mood.arena_cheer(facing);
        if (cheer > 0.0F) {
          // Keep the feet on the narrow tier. Stagger the gestures across
          // the benches instead of lifting every arm on the same frame.
          using Move = Animation::HumanoidShowcaseMove;
          auto const gesture =
              (seed & 1U) != 0U ? Move::GesturePoint : Move::GestureOpen;
          pose.overlay_clip =
              Animation::humanoid_showcase_clip(static_cast<std::uint8_t>(gesture));
          pose.overlay_phase = 0.40F + 0.20F * roll(seed, 11U);
          pose.overlay_weight = smooth(cheer - 0.38F * roll(seed, 12U));
        }
        break;
      }
      case AmbientRole::Weave:
        pose.clip = Animation::k_humanoid_idle_weave_clip;
        pose.phase = fract(stance_time / 2.8F + roll(seed, 1U));
        break;
      case AmbientRole::Kneel: {
        // Finish turning before lowering, then stand before turning back.
        // Leave the incoming walk blend alone during the first idle frames.
        const float idle = fract(stance_time / k_idle_cycle_seconds + roll(seed, 5U));
        const float edge = std::min(pose.dwell_time, pose.dwell_left);
        const float kneel = walks ? smooth((edge - k_turn_seconds) / 0.85F) : 1.0F;
        if (kneel <= 0.0F) {
          pose.clip = Animation::k_humanoid_idle_clip;
          pose.phase = idle;
          break;
        }
        pose.clip = Animation::k_humanoid_showcase_rest_kneel_clip;
        pose.phase = fract(stance_time / (5.0F + roll(seed, 20U)) + roll(seed, 21U));
        pose.blend_clip = Animation::k_humanoid_idle_clip;
        pose.blend_phase = idle;
        pose.blend_weight = 1.0F - kneel;
        break;
      }
      case AmbientRole::Haggle: {
        pose.clip = Animation::k_humanoid_idle_weave_clip;
        pose.phase = fract(stance_time / (3.4F + roll(seed, 2U)) + roll(seed, 1U));
        break;
      }
      default: {
        pose.clip = Animation::k_humanoid_idle_clip;
        pose.phase =
            fract(stance_time / k_idle_cycle_seconds + roll(seed, walks ? 5U : 1U));
        const float attention =
            walks ? smooth(std::min(pose.dwell_time, pose.dwell_left) / k_turn_seconds)
                  : 1.0F;
        pose.yaw += linger_turn * attention;
        break;
      }
      }
    }

    if (down_for < 0.0F) {
      react(pose, activity->mood, walks && !pose.dwelling, person.on_structure);
    }

    float body_sink = 0.0F;
    if (down_for >= 0.0F) {
      pose.clip = k_fall_clips[seed % k_fall_clips.size()];
      pose.phase = std::clamp(down_for / k_fall_seconds, 0.0F, 1.0F);
      pose.blend_clip = 0xFFFFU;
      pose.blend_weight = 0.0F;
      pose.overlay_clip = 0xFFFFU;
      body_sink = k_body_sink_depth *
                  smooth((down_for - k_body_linger_seconds) / k_body_sink_seconds);
    }
    const float standing =
        down_for >= 0.0F ? 1.0F - smooth(down_for / k_fall_drop_seconds) : 1.0F;

    const auto& rig = person.priest && priest_rig.valid() ? priest_rig : civilian_rig;
    QVector3D local = to_local.map(pose.position);
    float deck = 0.0F;
    for (const WalkSurface& surface : surfaces) {
      if (local.x() >= surface.min_x && local.x() <= surface.max_x &&
          local.z() >= surface.min_z && local.z() <= surface.max_z) {
        deck = std::max(deck, surface.top);
      }
    }
    // A raised deck is part of the building; the authored lift of a route
    // point off any deck is kept, measured from the ground beneath it.
    const float lift = person.on_structure || surfaces.empty() ? local.y() : deck;
    const QVector3D on_plane = ctx.model.map(QVector3D(local.x(), 0.0F, local.z()));
    const float base =
        person.on_structure || deck > 0.0F
            ? on_plane.y()
            : ambient_ground_height(ctx.world_view.terrain(), footing, local, on_plane);
    const QVector3D lifted =
        ctx.model.map(QVector3D(local.x(), lift * standing, local.z()));
    pose.position =
        QVector3D(lifted.x(), base + (lifted.y() - on_plane.y()), lifted.z());
    pose.position.setY(pose.position.y() - body_sink);

    QMatrix4x4 world;
    world.translate(pose.position);
    world.rotate(pose.yaw, 0.0F, 1.0F, 0.0F);
    add_civilian_actor(ctx,
                       rig,
                       CivilianActor{
                           .archetype = rig.idle,
                           .clip = pose.clip,
                           .phase = pose.phase,
                           .world = world,
                           .owner_id = owner,
                           .instance = instance++,
                           .seed = seed,
                           .distant = pixels >= 0.0F && pixels < 60.0F,
                           .blend_clip = pose.blend_clip,
                           .blend_phase = pose.blend_phase,
                           .blend_weight = pose.blend_weight,
                           .overlay_clip = pose.overlay_clip,
                           .overlay_phase = pose.overlay_phase,
                           .overlay_weight = pose.overlay_weight,
                       });
  }
  submit_civilian_actors(out, visibility * outside);
}

} // namespace Render::GL
