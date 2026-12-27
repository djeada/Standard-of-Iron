#include "render/entity/roman_nation_buildings_renderer.h"

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

#include "animation/clip_manifest.h"
#include "game/core/entity.h"
#include "render/entity/ambient_people.h"
#include "render/entity/ambient_visibility.h"
#include "render/entity/barracks_flag_renderer.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_state.h"
#include "render/entity/building_torches.h"
#include "render/entity/civilian_actor.h"
#include "render/entity/entity_presentation.h"
#include "render/entity/home_activity.h"
#include "render/entity/roman_nation_buildings_layout.h"
#include "render/entity/town_palette.h"
#include "render/frame/draw_context.h"
#include "render/frame/draw_resources.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/submitter.h"
#include "render/geom/primitives.h"

namespace Render::GL {

namespace {

constexpr float k_pi = 3.14159265F;
constexpr float k_far_metres = 130.0F;
constexpr float k_min_pixels = 22.0F;

constexpr std::uint16_t k_gesture_talk = Animation::k_humanoid_gesture_first_clip + 0U;
constexpr std::uint16_t k_gesture_nod = Animation::k_humanoid_gesture_first_clip + 3U;
constexpr std::uint16_t k_gesture_salute =
    Animation::k_humanoid_gesture_first_clip + 5U;
constexpr std::uint16_t k_gesture_read = Animation::k_humanoid_gesture_first_clip + 8U;

auto fract(float value) -> float {
  return value - std::floor(value);
}

auto frame_of(const DrawContext& ctx) -> QMatrix4x4 {
  QMatrix4x4 frame;
  frame.setColumn(0, QVector4D(ctx.model.column(0).toVector3D().normalized(), 0.0F));
  frame.setColumn(1, QVector4D(0.0F, 1.0F, 0.0F, 0.0F));
  frame.setColumn(2, QVector4D(ctx.model.column(2).toVector3D().normalized(), 0.0F));
  frame.setColumn(3, ctx.model.column(3));
  return frame;
}

struct Actor {
  bool crew{false};
  bool armed{false};
  QVector3D local;
  QVector3D look_at;
  std::uint16_t clip{Animation::k_humanoid_idle_clip};
  float phase{0.0F};
};

// Draws a fixed cast of building actors; returns false when nothing may be
// drawn (far away, fogged).
auto actors_visible(const DrawContext& ctx) -> bool {
  if (ctx.template_prewarm || ctx.distance_sq > k_far_metres * k_far_metres ||
      ctx.home_activity == nullptr || !ctx.home_activity->actors_allowed) {
    return false;
  }
  const QVector3D centre = ctx.model.column(3).toVector3D();
  const auto* fog = ctx.submission_visibility != nullptr
                        ? ctx.submission_visibility->snapshot()
                        : nullptr;
  return !(ctx.submission_fog_mode != SubmissionFogMode::Ignore && fog != nullptr &&
           fog->initialized && !fog->is_visible_world(centre.x(), centre.z()));
}

template <std::size_t N>
void submit_cast(const DrawContext& ctx,
                 ISubmitter& out,
                 const std::array<Actor, N>& cast,
                 std::size_t count) {
  const float pixels =
      ctx.screen_metrics.projected_radius_px_from_distance_sq(ctx.distance_sq, 1.0F);
  if (pixels >= 0.0F && pixels < k_min_pixels) {
    return;
  }
  const auto& civilian = nation_civilian_rig(false);
  const auto& crew = nation_crew_rig(false);
  if (!civilian.valid()) {
    return;
  }
  const auto owner = static_cast<std::uint32_t>(ctx.entity->get_id());
  const QMatrix4x4 frame = frame_of(ctx);
  const float visibility = std::min(
      ambient_visibility(ctx.distance_sq, k_far_metres, pixels, k_min_pixels),
      ctx.home_activity->people.share(ctx.distance_sq, static_cast<int>(count)));
  if (visibility <= 0.0F) {
    return;
  }
  begin_civilian_actors();
  std::uint16_t instance = 60;
  for (std::size_t i = 0; i < count; ++i) {
    const Actor& actor = cast[i];
    const NationCivilianRig& rig = actor.crew && crew.valid() ? crew : civilian;
    Render::Creature::ArchetypeId archetype = actor.crew ? rig.working : rig.idle;
    if (actor.armed && civilian.armed != Render::Creature::k_invalid_archetype) {
      archetype = civilian.armed;
    }
    const QVector3D world = frame.map(actor.local);
    const QVector3D target = frame.map(actor.look_at) - world;
    QMatrix4x4 placed;
    placed.translate(world);
    placed.rotate(std::atan2(target.x(), target.z()) * 180.0F / k_pi, 0.0F, 1.0F, 0.0F);
    add_civilian_actor(
        ctx,
        rig,
        CivilianActor{
            .archetype = archetype,
            .clip = actor.clip,
            .phase = std::clamp(actor.phase, 0.0F, 0.999F),
            .world = placed,
            .owner_id = owner,
            .instance = instance++,
            .seed = ambient_hash(owner * 2654435761U + static_cast<std::uint32_t>(i)),
            .distant = pixels >= 0.0F && pixels < 60.0F});
  }
  submit_civilian_actors(out, visibility);
}

void draw_banner(const DrawContext& ctx,
                 ISubmitter& out,
                 const QVector3D& team,
                 const QVector3D& base,
                 float height) {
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
  const QVector3D gold(0.80F, 0.64F, 0.30F);
  const QVector3D wood(0.27F, 0.21F, 0.16F);
  BarracksFlagRenderer::draw_hanging_banner(ctx,
                                            out,
                                            unit,
                                            ctx.resources->white(),
                                            team,
                                            gold,
                                            {.pole_base = base,
                                             .pole_height = height,
                                             .pole_radius = 0.045F,
                                             .banner_width = 0.70F,
                                             .banner_height = 0.95F,
                                             .wood = wood,
                                             .metal = gold},
                                            &cloth);
}

// ------------------------------------------------------------------ castra

namespace Castra = RomanCastra;

const std::array<QVector3D, 2> k_walk_patrol{
    QVector3D(-Castra::k_tower_x + 0.42F, 0.0F, Castra::k_half),
    QVector3D(Castra::k_tower_x - 0.42F, 0.0F, Castra::k_half)};
const std::array<QVector3D, 4> k_camp_patrol{QVector3D(-0.35F, 0.0F, 2.75F),
                                             QVector3D(-0.35F, 0.0F, -0.45F),
                                             QVector3D(-2.75F, 0.0F, -0.45F),
                                             QVector3D(-2.75F, 0.0F, 2.6F)};
const std::array<QVector3D, 3> k_water_route{QVector3D(0.35F, 0.0F, 2.85F),
                                             QVector3D(0.30F, 0.0F, 0.0F),
                                             Castra::k_fire +
                                                 QVector3D(0.55F, 0.0F, -0.35F)};

const std::array<AmbientPerson, 3> k_castra_walkers{{
    {.role = AmbientRole::Stroll,
     .route = k_walk_patrol,
     .facing = QVector3D(0.0F, 0.0F, 9.0F),
     .linger = AmbientRole::Stand},
    {.role = AmbientRole::Stroll,
     .route = k_camp_patrol,
     .facing = QVector3D(-1.5F, 0.0F, 1.0F),
     .linger = AmbientRole::Stand},
    {.role = AmbientRole::Porter,
     .route = k_water_route,
     .facing = Castra::k_fire,
     .linger = AmbientRole::Kneel},
}};
const std::array<WalkSurface, 1> k_castra_surfaces{{
    {.min_x = -Castra::k_tower_x - 0.5F,
     .max_x = Castra::k_tower_x + 0.5F,
     .min_z = Castra::k_half - 0.5F,
     .max_z = Castra::k_half + 0.5F,
     .top = Castra::k_tower_deck},
}};

void submit_castra_people(const DrawContext& ctx, ISubmitter& out) {
  if (!actors_visible(ctx)) {
    return;
  }
  const float t = ctx.animation_time;
  const float deck = Castra::k_tower_deck;
  const QVector3D outside(0.0F, 0.0F, 12.0F);
  const QVector3D p = Castra::k_praetorium;
  const QVector3D fire = Castra::k_fire;
  const float speech = fract(t / 9.0F);
  const std::array<Actor, 9> cast{{
      // Sentries on the gate towers, looking out over the ditch.
      {.armed = true,
       .local = QVector3D(-Castra::k_tower_x, deck, Castra::k_half),
       .look_at = QVector3D(-Castra::k_tower_x - 2.0F, deck, 12.0F),
       .phase = fract(t / 8.0F)},
      {.armed = true,
       .local = QVector3D(Castra::k_tower_x, deck, Castra::k_half),
       .look_at = QVector3D(Castra::k_tower_x + 2.0F, deck, 12.0F) + outside * 0.0F,
       .phase = fract(t / 8.0F + 0.4F)},
      // Supper round the fire.
      {.local = fire + QVector3D(-0.75F, 0.0F, 0.0F),
       .look_at = fire,
       .clip = Animation::k_humanoid_showcase_rest_sit_clip,
       .phase = fract(t / 9.0F)},
      {.local = fire + QVector3D(0.05F, 0.0F, 0.75F),
       .look_at = fire,
       .clip = Animation::k_humanoid_showcase_rest_sit_knees_clip,
       .phase = fract(t / 11.0F + 0.3F)},
      {.crew = true,
       .local = fire + QVector3D(0.55F, 0.0F, -0.45F),
       .look_at = fire,
       .clip = Animation::k_humanoid_showcase_rest_kneel_clip,
       .phase = fract(t / 3.0F)},
      // The centurion at the standards briefing two of his men.
      {.armed = true,
       .local = p + QVector3D(0.0F, 0.0F, 1.45F),
       .look_at = p + QVector3D(0.0F, 0.0F, 3.0F),
       .clip = speech < 0.6F ? k_gesture_talk : k_gesture_read,
       .phase = speech < 0.6F ? speech / 0.6F : (speech - 0.6F) / 0.4F},
      {.armed = true,
       .local = p + QVector3D(-0.40F, 0.0F, 2.30F),
       .look_at = p + QVector3D(0.0F, 0.0F, 1.45F),
       .clip = speech > 0.55F && speech < 0.75F ? k_gesture_salute : k_gesture_nod,
       .phase = speech > 0.55F && speech < 0.75F ? (speech - 0.55F) / 0.2F
                                                 : fract(t / 4.0F)},
      {.armed = true,
       .local = p + QVector3D(0.42F, 0.0F, 2.35F),
       .look_at = p + QVector3D(0.0F, 0.0F, 1.45F),
       .clip = Animation::k_humanoid_idle_clip,
       .phase = fract(t / 8.0F + 0.5F)},
      // A soldier mending kit by his tent.
      {.local = Castra::k_tents[4] + QVector3D(0.0F, 0.0F, 0.85F),
       .look_at = Castra::k_tents[4] + QVector3D(0.0F, 0.0F, 2.0F),
       .clip = Animation::k_humanoid_idle_weave_clip,
       .phase = fract(t / 2.8F)},
  }};
  submit_cast(ctx, out, cast, cast.size());
  submit_ambient_people(ctx, out, false, k_castra_walkers, k_castra_surfaces, "castra");
}

const std::array<QVector3D, 1> k_castra_smoke{Castra::k_fire +
                                              QVector3D(0.0F, 0.7F, 0.0F)};

// ----------------------------------------------------------------- fabrica

namespace Fabrica = RomanFabrica;

const std::array<QVector3D, 3> k_charcoal_route{
    Fabrica::k_charcoal + QVector3D(-0.6F, 0.0F, -0.2F),
    QVector3D(2.55F, 0.0F, 0.9F),
    Fabrica::k_forges[1] + QVector3D(0.95F, 0.0F, 0.55F)};
const std::array<AmbientPerson, 1> k_fabrica_walkers{{
    {.role = AmbientRole::Porter,
     .route = k_charcoal_route,
     .facing = Fabrica::k_forges[1],
     .linger = AmbientRole::Stand},
}};

void submit_fabrica_people(const DrawContext& ctx, ISubmitter& out) {
  if (!actors_visible(ctx)) {
    return;
  }
  const float t = ctx.animation_time;
  const auto owner = static_cast<std::uint32_t>(ctx.entity->get_id());
  const float offset = static_cast<float>(owner % 13U) * 0.07F;
  const QVector3D a0 = Fabrica::k_anvils[0];
  const QVector3D a1 = Fabrica::k_anvils[1];
  const float inspect = fract(t / 10.0F);
  const std::array<Actor, 6> cast{{
      // Two smiths beating out blades, out of step with each other.
      {.crew = true,
       .local = a0 + QVector3D(0.0F, 0.0F, 0.62F),
       .look_at = a0,
       .clip = Animation::k_humanoid_construct_hammer_clip,
       .phase = fract(t / 0.95F + offset)},
      {.crew = true,
       .local = a1 + QVector3D(0.0F, 0.0F, 0.62F),
       .look_at = a1,
       .clip = Animation::k_humanoid_construct_hammer_clip,
       .phase = fract(t / 1.10F + offset + 0.45F)},
      // The bellows boy.
      {.crew = true,
       .local = Fabrica::k_forges[0] + QVector3D(-0.85F, 0.0F, 0.45F),
       .look_at = Fabrica::k_forges[0] + QVector3D(-0.85F, 0.0F, -0.5F),
       .clip = Animation::k_humanoid_idle_weave_clip,
       .phase = fract(t / 1.6F)},
      // Sharpening at the grindstone.
      {.crew = true,
       .local = Fabrica::k_grindstone + QVector3D(0.0F, 0.0F, 0.55F),
       .look_at = Fabrica::k_grindstone,
       .clip = Animation::k_humanoid_construct_saw_clip,
       .phase = fract(t / 1.4F)},
      // The praefectus fabrum checks the tally, then the work.
      {.armed = true,
       .local = QVector3D(0.0F, 0.0F, 1.55F),
       .look_at = inspect < 0.5F ? QVector3D(0.0F, 0.0F, 3.0F) : a0,
       .clip = inspect < 0.5F ? k_gesture_read : k_gesture_talk,
       .phase = inspect < 0.5F ? inspect / 0.5F : (inspect - 0.5F) / 0.5F},
      // Quenching: a smith's mate at the trough.
      {.crew = true,
       .local = Fabrica::k_quench + QVector3D(0.0F, 0.0F, 0.50F),
       .look_at = Fabrica::k_quench,
       .clip = Animation::k_humanoid_showcase_rest_kneel_clip,
       .phase = fract(t / 3.2F)},
  }};
  submit_cast(ctx, out, cast, cast.size());
  submit_ambient_people(ctx, out, false, k_fabrica_walkers, {}, "fabrica");
}

const std::array<QVector3D, 2> k_fabrica_smoke{
    Fabrica::k_forges[0] + QVector3D(0.0F, Fabrica::k_flue_top, 0.0F),
    Fabrica::k_forges[1] + QVector3D(0.0F, Fabrica::k_flue_top, 0.0F)};

// ---------------------------------------------------------------- register

enum class RomanBuilding : std::uint8_t {
  Castra,
  Fabrica
};

void register_one(EntityRendererRegistry& registry,
                  std::string_view nation_slug,
                  RomanBuilding which) {
  const bool castra = which == RomanBuilding::Castra;
  const QVector3D scale =
      castra ? Castra::k_selection_scale : Fabrica::k_selection_scale;
  const BuildingSelectionStyle selection{scale.x(), scale.z()};
  register_building_renderer(
      registry,
      nation_slug,
      castra ? "castra" : "fabrica",
      [castra, selection, set = static_cast<const BuildingArchetypeSet*>(nullptr)](
          const DrawContext& ctx,
          const EntityPresentation& presentation,
          ISubmitter& out) mutable {
        if (ctx.entity == nullptr) {
          return;
        }
        if (set == nullptr) {
          set = &building_archetype_set(castra ? "roman_castra" : "roman_fabrica");
        }
        const BuildingState state = presented_building_state(presentation, ctx);
        const QVector3D team = Render::entity_color(*ctx.entity);
        submit_building_instance(
            out,
            ctx,
            set->for_state(state),
            roman_town_palette(
                team, static_cast<std::uint32_t>(ctx.entity->get_id()), state));
        draw_building_selection_overlay(out, ctx, selection);
        if (state == BuildingState::Destroyed) {
          return;
        }
        if (castra) {
          draw_banner(ctx,
                      out,
                      team,
                      QVector3D(Castra::k_tower_x + 0.30F,
                                Castra::k_tower_deck,
                                Castra::k_half - 0.30F),
                      1.7F);
          submit_cookfire_smoke(ctx, out, k_castra_smoke);
          submit_castra_people(ctx, out);
        } else {
          submit_cookfire_smoke(ctx, out, k_fabrica_smoke);
          submit_fabrica_people(ctx, out);
        }
      });
}

} // namespace

void register_roman_nation_building_renderers(EntityRendererRegistry& registry) {
  for (const std::string_view nation : {"roman", "carthage"}) {
    register_one(registry, nation, RomanBuilding::Castra);
    register_one(registry, nation, RomanBuilding::Fabrica);
  }
}

} // namespace Render::GL
