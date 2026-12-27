#include "render/entity/mercenary_camp_renderer.h"

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>
#include <unordered_map>

#include "animation/clip_manifest.h"
#include "game/core/component_core.h"
#include "game/core/entity.h"
#include "render/creature/horse/dimensions.h"
#include "render/creature/horse/horse_components.h"
#include "render/creature/horse/horse_motion.h"
#include "render/creature/horse/horse_renderer_base.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/entity/ambient_visibility.h"
#include "render/entity/barracks_flag_renderer.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_state.h"
#include "render/entity/building_torches.h"
#include "render/entity/civilian_actor.h"
#include "render/entity/entity_presentation.h"
#include "render/entity/home_activity.h"
#include "render/entity/mercenary_camp_layout.h"
#include "render/entity/town_palette.h"
#include "render/frame/draw_context.h"
#include "render/frame/draw_resources.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/submitter.h"
#include "render/geom/primitives.h"

namespace Render::GL {

namespace {

using namespace MercenaryCamp;

constexpr float k_pi = 3.14159265F;
constexpr float k_far_metres = 130.0F;
constexpr float k_full_lod_metres = 60.0F;
constexpr float k_min_pixels = 22.0F;
// Cavalry mounts are drawn at the horseman's render scale (troops/base.json).
constexpr float k_horse_render_scale = 0.8F;
constexpr std::size_t k_horse_count = 2;

// Showcase gestures, in the order of humanoid_showcase_clip's gesture table.
constexpr std::uint16_t k_gesture_talk = Animation::k_humanoid_gesture_first_clip + 0U;
constexpr std::uint16_t k_gesture_shrug = Animation::k_humanoid_gesture_first_clip + 2U;
constexpr std::uint16_t k_gesture_crossed =
    Animation::k_humanoid_gesture_first_clip + 4U;
constexpr std::uint16_t k_gesture_read = Animation::k_humanoid_gesture_first_clip + 8U;

auto fract(float value) -> float {
  return value - std::floor(value);
}

auto roll(std::uint32_t seed, std::uint32_t salt) -> float {
  return static_cast<float>(ambient_hash(seed ^ (salt * 0x9e3779b9U)) & 0xffffU) /
         65536.0F;
}

auto camp_frame(const DrawContext& ctx) -> QMatrix4x4 {
  QMatrix4x4 frame;
  frame.setColumn(0, QVector4D(ctx.model.column(0).toVector3D().normalized(), 0.0F));
  frame.setColumn(1, QVector4D(0.0F, 1.0F, 0.0F, 0.0F));
  frame.setColumn(2, QVector4D(ctx.model.column(2).toVector3D().normalized(), 0.0F));
  frame.setColumn(3, ctx.model.column(3));
  return frame;
}

auto yaw_towards(const QVector3D& from, const QVector3D& to) -> float {
  const QVector3D d = to - from;
  return std::atan2(d.x(), d.z()) * 180.0F / k_pi;
}

struct CampHorses {
  std::array<HorseProfile, k_horse_count> profiles{};
  std::array<Render::Creature::HorseAnimationStateComponent, k_horse_count> states{};
  float last_seen{0.0F};
  bool baked{false};
};

struct CampHistory {
  std::unordered_map<Engine::Core::EntityID, CampHorses> camps;
  float last_sweep{0.0F};
};

void draw_horses(const DrawContext& ctx,
                 ISubmitter& out,
                 const QMatrix4x4& frame,
                 CampHorses& horses,
                 std::uint32_t owner,
                 Render::Creature::CreatureLOD lod) {
  using Render::Creature::Pipeline::CreatureKind;
  using Render::Creature::Pipeline::UnitVisualSpec;
  static const HorseRendererBase k_horse(UnitVisualSpec{
      .debug_name = "horse/mercenary_camp", .kind = CreatureKind::Horse});
  if (!horses.baked) {
    // Numidian ponies: bareback, rope halters, saddle cloths in camp colours.
    const std::array<QVector3D, k_horse_count> cloth{QVector3D(0.55F, 0.18F, 0.12F),
                                                     QVector3D(0.42F, 0.30F, 0.16F)};
    for (std::size_t i = 0; i < k_horse_count; ++i) {
      horses.profiles[i] = make_horse_profile(
          ambient_hash(owner * 2246822519U + static_cast<std::uint32_t>(i) * 131U),
          QVector3D(0.30F, 0.20F, 0.12F),
          cloth[i]);
      horses.states[i] = {};
    }
    horses.baked = true;
  }
  const std::array<QVector3D, k_horse_count> spots{k_horse_a, k_horse_b};
  for (std::size_t i = 0; i < k_horse_count; ++i) {
    DrawContext draft = ctx;
    draft.entity = nullptr;
    draft.selected = false;
    draft.hovered = false;
    draft.model = frame;
    draft.model.translate(spots[i]);
    // Horses shift their weight and swing their heads round from time to time.
    const float sway =
        8.0F * std::sin(ctx.animation_time * 0.23F + static_cast<float>(i) * 2.1F);
    draft.model.rotate(k_horse_yaw + sway, 0.0F, 1.0F, 0.0F);
    draft.model.scale(k_horse_render_scale);
    HumanoidAnimationContext locomotion;
    locomotion.inputs.time = ctx.animation_time;
    locomotion.gait.speed = 0.0F;
    locomotion.gait.state = HumanoidMotionState::Idle;
    const auto gait = evaluate_horse_motion(horses.profiles[i],
                                            locomotion.inputs,
                                            locomotion,
                                            &horses.states[i],
                                            k_horse_render_scale);
    k_horse.render(
        draft, locomotion.inputs, locomotion, horses.profiles[i], &gait, out, lod);
  }
}

struct Actor {
  const NationCivilianRig* rig{nullptr};
  Render::Creature::ArchetypeId archetype{Render::Creature::k_invalid_archetype};
  QVector3D local;
  QVector3D look_at;
  std::uint16_t clip{Animation::k_humanoid_idle_clip};
  float phase{0.0F};
  float yaw_offset{0.0F};
};

// A bout of fisticuffs on a fixed beat: one throws, the other blocks or takes
// it, then they swap; every few exchanges both back off and circle.
struct BrawlBeat {
  std::uint16_t attacker_clip;
  std::uint16_t defender_clip;
  bool a_attacks;
};
constexpr std::array<BrawlBeat, 8> k_brawl{{
    {Animation::k_humanoid_unarmed_jab_clip,
     Animation::k_humanoid_react_block_clip,
     true},
    {Animation::k_humanoid_unarmed_jab_clip,
     Animation::k_humanoid_react_block_clip,
     true},
    {Animation::k_humanoid_unarmed_cross_clip,
     Animation::k_humanoid_react_flinch_clip,
     false},
    {Animation::k_humanoid_unarmed_hook_clip,
     Animation::k_humanoid_react_block_clip,
     true},
    {Animation::k_humanoid_unarmed_jab_clip,
     Animation::k_humanoid_react_flinch_clip,
     false},
    {Animation::k_humanoid_unarmed_cross_clip,
     Animation::k_humanoid_react_block_clip,
     false},
    {Animation::k_humanoid_unarmed_hook_clip,
     Animation::k_humanoid_react_stagger_clip,
     true},
    {Animation::k_humanoid_idle_clip, Animation::k_humanoid_idle_clip, true},
}};
constexpr float k_brawl_beat_seconds = 1.05F;

void submit_camp_people(const DrawContext& ctx,
                        ISubmitter& out,
                        const QMatrix4x4& frame,
                        std::uint32_t owner,
                        bool hiring) {
  auto* activity = ctx.home_activity;
  if (activity == nullptr || !activity->actors_allowed) {
    return;
  }
  const float pixels =
      ctx.screen_metrics.projected_radius_px_from_distance_sq(ctx.distance_sq, 1.0F);
  if (pixels >= 0.0F && pixels < k_min_pixels) {
    return;
  }
  const auto& civilian = nation_civilian_rig(true);
  const auto& crew = nation_crew_rig(true);
  if (!civilian.valid()) {
    return;
  }
  const auto& worker = crew.valid() ? crew : civilian;
  const auto armed = civilian.armed != Render::Creature::k_invalid_archetype
                         ? civilian.armed
                         : civilian.idle;
  const float t = ctx.animation_time;

  std::array<Actor, 12> cast{};
  std::size_t count = 0;
  const auto add = [&](const Actor& actor) {
    cast[count++] = actor;
  };

  // Round the fire.
  add({.rig = &civilian,
       .archetype = civilian.idle,
       .local = k_fire + QVector3D(-1.05F, 0.0F, 0.05F),
       .look_at = k_fire,
       .clip = Animation::k_humanoid_showcase_rest_sit_clip,
       .phase = fract(t / 9.0F)});
  add({.rig = &worker,
       .archetype = worker.idle,
       .local = k_fire + QVector3D(0.95F, 0.0F, -0.72F),
       .look_at = k_fire,
       .clip = Animation::k_humanoid_showcase_rest_sit_knees_clip,
       .phase = fract(t / 11.0F + 0.4F)});
  add({.rig = &civilian,
       .archetype = civilian.idle,
       .local = k_fire + QVector3D(0.30F, 0.0F, 0.95F),
       .look_at = k_fire,
       .clip = Animation::k_humanoid_showcase_rest_kneel_clip,
       .phase = fract(t / 3.0F)});

  // The brawl and the ring of jeering onlookers.
  const float bout = t / k_brawl_beat_seconds + roll(owner, 3U) * 8.0F;
  const auto beat_index = static_cast<std::size_t>(
      std::fmod(std::floor(bout), static_cast<float>(k_brawl.size())));
  const BrawlBeat& beat = k_brawl[beat_index];
  const float beat_phase = fract(bout);
  const QVector3D fighter_a = k_brawl_ring + QVector3D(-0.36F, 0.0F, 0.0F);
  const QVector3D fighter_b = k_brawl_ring + QVector3D(0.36F, 0.0F, 0.0F);
  const bool pause = beat.attacker_clip == Animation::k_humanoid_idle_clip;
  const float circle = pause ? std::sin(beat_phase * k_pi) * 0.12F : 0.0F;
  add({.rig = &civilian,
       .archetype = civilian.idle,
       .local = fighter_a + QVector3D(-circle, 0.0F, circle),
       .look_at = fighter_b,
       .clip = pause ? Animation::k_humanoid_combat_ready_clip
                     : (beat.a_attacks ? beat.attacker_clip : beat.defender_clip),
       .phase = pause ? fract(t / 2.0F) : beat_phase});
  add({.rig = &worker,
       .archetype = worker.idle,
       .local = fighter_b + QVector3D(circle, 0.0F, -circle),
       .look_at = fighter_a,
       .clip = pause ? Animation::k_humanoid_combat_ready_clip
                     : (beat.a_attacks ? beat.defender_clip : beat.attacker_clip),
       .phase = pause ? fract(t / 2.0F + 0.5F) : beat_phase});
  const std::array<QVector3D, 3> crowd{
      k_brawl_ring + QVector3D(-0.35F, 0.0F, k_brawl_radius + 0.45F),
      k_brawl_ring + QVector3D(0.55F, 0.0F, k_brawl_radius + 0.30F),
      k_brawl_ring + QVector3D(-k_brawl_radius - 0.45F, 0.0F, -0.35F)};
  for (std::size_t i = 0; i < crowd.size(); ++i) {
    const auto salt = static_cast<std::uint32_t>(i) + 11U;
    const float cycle = 4.2F + roll(owner, salt) * 1.6F;
    const float local_t = fract(t / cycle + roll(owner, salt + 7U));
    // Cheer when a punch lands, otherwise watch.
    const bool cheering = local_t < 0.42F;
    add({.rig = &civilian,
         .archetype = i == 1 ? armed : civilian.idle,
         .local = crowd[i],
         .look_at = k_brawl_ring,
         .clip = cheering ? (i % 2 == 0 ? Animation::k_humanoid_taunt_cynical_clip
                                        : Animation::k_humanoid_taunt_dismissive_clip)
                          : Animation::k_humanoid_idle_clip,
         .phase = cheering ? local_t / 0.42F
                           : fract(t / 8.0F + 0.2F * static_cast<float>(i))});
  }

  // The Balearic slinger: wind up, loose, watch the stone, pick up another.
  {
    const float cycle = 3.4F;
    const float s = fract(t / cycle + roll(owner, 21U));
    add({.rig = &civilian,
         .archetype = armed,
         .local = k_sling_mark,
         .look_at = k_sling_target,
         .clip = s < 0.55F ? Animation::k_humanoid_sling_throw_clip
                           : Animation::k_humanoid_idle_clip,
         .phase = s < 0.55F ? s / 0.55F : fract(t / 8.0F)});
  }

  // The paymaster at his table, and a hireling haggling over the price.
  {
    const QVector3D table = k_pavilion + QVector3D(0.0F, 0.0F, 0.45F + 0.62F);
    const QVector3D paymaster = k_pavilion + QVector3D(0.0F, 0.0F, 0.45F - 0.45F);
    const float h = fract(t / (hiring ? 4.0F : 7.5F) + roll(owner, 31U));
    // He reads the ledger, names a price; the hireling folds his arms, shrugs.
    add({.rig = &civilian,
         .archetype = civilian.idle,
         .local = paymaster,
         .look_at = table,
         .clip = h < 0.5F ? k_gesture_read : k_gesture_talk,
         .phase = h < 0.5F ? h / 0.5F : (h - 0.5F) / 0.5F});
    const float g = fract(h + 0.5F);
    add({.rig = &civilian,
         .archetype = armed,
         .local = table,
         .look_at = paymaster,
         .clip = g < 0.5F ? k_gesture_crossed : k_gesture_shrug,
         .phase = g < 0.5F ? g / 0.5F : (g - 0.5F) / 0.5F});
  }

  // A groom brushing down the horses.
  add({.rig = &worker,
       .archetype = worker.idle,
       .local = QVector3D(
           k_horse_a.x() + 0.15F, 0.0F, (k_horse_a.z() + k_horse_b.z()) * 0.5F),
       .look_at = k_horse_a,
       .clip = Animation::k_humanoid_idle_weave_clip,
       .phase = fract(t / 2.8F)});

  const bool distant = pixels >= 0.0F && pixels < 60.0F;
  const float visibility =
      std::min(ambient_visibility(ctx.distance_sq, k_far_metres, pixels, k_min_pixels),
               activity->people.share(ctx.distance_sq, static_cast<int>(count)));
  if (visibility <= 0.0F) {
    return;
  }
  begin_civilian_actors();
  std::uint16_t instance = 40;
  for (std::size_t i = 0; i < count; ++i) {
    const Actor& actor = cast[i];
    if (actor.rig == nullptr || !actor.rig->valid()) {
      continue;
    }
    const QVector3D world = frame.map(actor.local);
    const float yaw = yaw_towards(world, frame.map(actor.look_at)) + actor.yaw_offset;
    QMatrix4x4 placed;
    placed.translate(world);
    placed.rotate(yaw, 0.0F, 1.0F, 0.0F);
    const std::uint32_t seed =
        ambient_hash(owner * 747796405U + static_cast<std::uint32_t>(i) * 13U + 5U);
    add_civilian_actor(ctx,
                       *actor.rig,
                       CivilianActor{.archetype = actor.archetype,
                                     .clip = actor.clip,
                                     .phase = std::clamp(actor.phase, 0.0F, 0.999F),
                                     .world = placed,
                                     .owner_id = owner,
                                     .instance = instance++,
                                     .seed = seed,
                                     .distant = distant});
  }
  submit_civilian_actors(out, visibility);
}

void draw_camp_banner(const DrawContext& ctx, ISubmitter& out, const QVector3D& team) {
  if (ctx.resources == nullptr) {
    return;
  }
  Mesh* unit = ctx.resources->unit();
  if (unit == nullptr) {
    unit = get_unit_cube();
  }
  BarracksFlagRenderer::ClothBannerResources cloth;
  cloth.cloth_mesh = ctx.resources->banner_mesh();
  cloth.banner_shader = ctx.resources->banner_shader();
  const QVector3D bronze(0.62F, 0.46F, 0.21F);
  const QVector3D purple(0.40F, 0.14F, 0.38F);
  const QVector3D base =
      k_pavilion +
      QVector3D(-k_pavilion_half_x - 0.45F, 0.0F, k_pavilion_half_z + 0.35F);
  BarracksFlagRenderer::draw_hanging_banner(ctx,
                                            out,
                                            unit,
                                            ctx.resources->white(),
                                            team,
                                            purple,
                                            {.pole_base = base,
                                             .pole_height = 3.4F,
                                             .pole_radius = 0.05F,
                                             .banner_width = 0.85F,
                                             .banner_height = 1.15F,
                                             .wood = QVector3D(0.30F, 0.20F, 0.15F),
                                             .metal = bronze},
                                            &cloth);
}

const std::array<QVector3D, 1> k_smoke{k_fire + QVector3D(0.0F, 0.75F, 0.0F)};

void register_camp(EntityRendererRegistry& registry, std::string_view nation_slug) {
  auto history = std::make_shared<CampHistory>();
  const BuildingSelectionStyle selection{k_selection_scale.x(), k_selection_scale.z()};
  register_building_renderer(
      registry,
      nation_slug,
      "mercenary_camp",
      [history, selection, set = static_cast<const BuildingArchetypeSet*>(nullptr)](
          const DrawContext& ctx,
          const EntityPresentation& presentation,
          ISubmitter& out) mutable {
        if (ctx.entity == nullptr) {
          return;
        }
        if (set == nullptr) {
          set = &building_archetype_set("carthage_mercenary_camp");
        }
        const BuildingState state = presented_building_state(presentation, ctx);
        const QVector3D team = Render::entity_color(*ctx.entity);
        submit_building_instance(
            out, ctx, set->for_state(state), carthage_town_palette(team, 0U, state));
        draw_building_selection_overlay(out, ctx, selection);
        if (state == BuildingState::Destroyed) {
          return;
        }
        draw_camp_banner(ctx, out, team);
        submit_cookfire_smoke(ctx, out, k_smoke);
        if (ctx.template_prewarm || ctx.distance_sq > k_far_metres * k_far_metres) {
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
        const QMatrix4x4 frame = camp_frame(ctx);

        if (ctx.animation_time < history->last_sweep) {
          history->camps.clear();
          history->last_sweep = ctx.animation_time;
        }
        if (ctx.animation_time - history->last_sweep > 10.0F) {
          std::erase_if(history->camps, [&ctx](const auto& item) {
            return ctx.animation_time - item.second.last_seen > 30.0F;
          });
          history->last_sweep = ctx.animation_time;
        }
        CampHorses transient;
        CampHorses& horses = should_persist_animation_state(ctx)
                                 ? history->camps[ctx.entity->get_id()]
                                 : transient;
        horses.last_seen = ctx.animation_time;
        draw_horses(ctx,
                    out,
                    frame,
                    horses,
                    owner,
                    ctx.distance_sq < k_full_lod_metres * k_full_lod_metres
                        ? Render::Creature::CreatureLOD::Full
                        : Render::Creature::CreatureLOD::Minimal);

        const auto* production =
            ctx.entity->registry() != nullptr
                ? ctx.entity->registry()->try_get<Engine::Core::ProductionComponent>(
                      ctx.entity->get_id())
                : nullptr;
        submit_camp_people(
            ctx, out, frame, owner, production != nullptr && production->in_progress);
      });
}

} // namespace

void register_mercenary_camp_renderers(EntityRendererRegistry& registry) {
  register_camp(registry, "carthage");
  register_camp(registry, "roman");
}

} // namespace Render::GL
