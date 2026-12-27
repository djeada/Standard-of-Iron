#include "render/entity/siege_renderer_common.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <unordered_map>

#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/death_sequence.h"
#include "game/core/world.h"
#include "render/entity/cart_wheel.h"
#include "render/entity/turned_profile.h"
#include "render/frame/draw_resources.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/terrain_contact.h"
#include "render/geom/primitives.h"
#include "render/geom/shared_geometry_cache.h"
#include "render/geom/transforms.h"

namespace Render::GL {

namespace {
constexpr float k_siege_max_ground_tilt_degrees = 20.0F;

// Match the sixteen facets of the cart rim. The iron band fits over the
// outer edge, leaving both cheeks of the timber visible.
auto wheel_tyre() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("siege/wheel_tyre"), [] {
        constexpr std::array<ProfileRing, 7> rings{{
            {0, .977F},
            {.13F, 1},
            {.87F, 1},
            {1, .977F},
            {1, .929F},
            {0, .929F},
            {0, .977F},
        }};
        return turned_profile(rings, 16, false);
      });
  return mesh;
}
} // namespace

auto siege_winding(float progress) -> float {
  const float t = std::clamp(progress, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

auto siege_release(float progress) -> float {

  const float t = std::clamp(progress / 0.24F, 0.0F, 1.0F);
  const float remaining = 1.0F - t;
  return 1.0F - remaining * remaining * remaining;
}

auto siege_motion(const DrawContext& ctx,
                  SiegeTravelState& state,
                  float wheel_radius,
                  float half_track) -> SiegeMotion {
  constexpr float tau = 2.0F * std::numbers::pi_v<float>;
  const auto position = ctx.model.column(3).toVector3D();
  const auto forward = ctx.model.column(2).toVector3D().normalized();
  const float yaw = std::atan2(forward.x(), forward.z());
  const float scale = std::max(ctx.model.column(0).toVector3D().length(), 0.001F);
  const float dt = ctx.animation_time - state.time;
  const auto delta = position - state.position;
  bool advance = true;
  if (!state.initialized || dt < 0.0F || dt > 1.0F || delta.lengthSquared() > 36.0F) {
    const SiegeCrewState crew = state.crew;
    state = {};
    state.crew = crew;
    state.initialized = true;
  } else if (dt > 0.0F) {
    const float turn = std::remainder(yaw - state.yaw, tau);
    const float mid_yaw = state.yaw + turn * 0.5F;
    const float travel =
        (delta.x() * std::sin(mid_yaw) + delta.z() * std::cos(mid_yaw)) / scale;
    const float radius = std::max(wheel_radius, 0.01F);
    state.left_roll =
        std::remainder(state.left_roll + (travel + turn * half_track) / radius, tau);
    state.right_roll =
        std::remainder(state.right_roll + (travel - turn * half_track) / radius, tau);

    const float pivot = std::abs(turn) * half_track * scale;
    state.travelled += delta.length() + pivot;
    const float speed = std::clamp((delta.length() + pivot) / dt, 0.0F, 1.0F);
    state.movement += (speed - state.movement) * (1.0F - std::exp(-dt * 7.0F));
  } else {

    advance = false;
  }
  if (advance) {
    state.position = position;
    state.yaw = yaw;
    state.time = ctx.animation_time;
  }
  const float rolling = (state.left_roll + state.right_roll) * 0.5F;
  const float jolt = state.movement * (0.65F * std::sin(rolling * 4.0F) +
                                       0.35F * std::sin(rolling * 7.0F + 1.3F));
  SiegeMotion result{state.left_roll, state.right_roll, state.movement, 0.0F, jolt};
  if (ctx.entity != nullptr && ctx.world != nullptr) {

    const auto* loading = ctx.world->try_get<Engine::Core::CatapultLoadingComponent>(
        ctx.entity->get_id());
    if (loading != nullptr &&
        loading->state ==
            Engine::Core::CatapultLoadingComponent::LoadingState::Firing) {
      const float t = loading->get_firing_progress();
      result.recoil =
          std::sin(std::min(t / 0.16F, 1.0F) * std::numbers::pi_v<float> * 0.5F) *
          std::exp(-5.0F * t) * (1.0F - t);
    }
  }
  return result;
}

auto siege_body_model(const DrawContext& ctx, const SiegeMotion& motion) -> QMatrix4x4 {
  auto model = ctx.model;

  Render::tilt_model_to_ground(
      model, ctx.world_view.terrain_or_empty(), k_siege_max_ground_tilt_degrees);
  const float rolling = (motion.left_roll + motion.right_roll) * 0.5F;
  model.translate(0.0F,
                  std::sin(rolling * 4.0F) * 0.006F * motion.movement,
                  -0.035F * motion.recoil);
  model.translate(0.0F, 0.18F, 0.0F);
  model.rotate(-2.2F * motion.recoil +
                   std::sin(rolling * 2.0F) * 0.65F * motion.movement,
               1.0F,
               0.0F,
               0.0F);
  model.rotate(
      (std::sin(motion.left_roll * 3.0F) + std::sin(motion.right_roll * 3.0F)) *
          0.375F * motion.movement,
      0.0F,
      0.0F,
      1.0F);
  model.translate(0.0F, -0.18F, 0.0F);
  return model;
}

void draw_siege_wheel(ISubmitter& out,
                      Texture* white,
                      const QMatrix4x4& model,
                      const QVector3D& hub,
                      float radius,
                      float roll,
                      const QVector3D& wood,
                      const QVector3D& iron,
                      const QVector3D& bronze) {
  auto wheel = model;
  wheel.translate(hub);
  wheel.rotate(roll * 180.0F / std::numbers::pi_v<float>, 1.0F, 0.0F, 0.0F);
  const auto axial = [&](Mesh* mesh, float half, float r, const QVector3D& color) {
    const QVector3D axis(half, 0, 0);
    const auto part = Render::Geom::cylinder_between(-axis, axis, r);
    out.mesh(mesh, wheel * part, color, white);
  };
  axial(cart_rim(), radius * .11F, radius * .947F, wood);
  axial(wheel_tyre(), radius * .09F, radius, iron);

  auto* spoke = get_unit_tapered_cylinder(1.F, .72F, 8);
  for (int i = 0; i < 8; ++i) {
    const float angle = static_cast<float>(i) * std::numbers::pi_v<float> * .25F;
    const auto radial = QVector3D(0, std::sin(angle), std::cos(angle)) * radius;
    const auto shaft =
        Render::Geom::cylinder_between(radial * .22F, radial * .81F, radius * .08F);
    out.mesh(spoke, wheel * shaft, wood * 1.08F, white);
  }

  auto* hub_mesh = get_unit_cylinder(12);
  const float half = std::max(.045F, radius * .16F);
  axial(hub_mesh, half, radius * .25F, wood);
  axial(hub_mesh, half + .010F, radius * .16F, bronze);
  axial(hub_mesh, half + .014F, radius * .07F, iron);
}

void draw_siege_regalia(const DrawContext& ctx,
                        ISubmitter& out,
                        Mesh* cube,
                        Texture* white,
                        const QVector3D& team,
                        const QVector3D& base_bronze,
                        bool ballista) {
  const float promotion = Render::equipment_progress(ctx.entity);
  constexpr QVector3D k_antique_bronze{0.84F, 0.68F, 0.36F};
  const auto bronze =
      base_bronze + (k_antique_bronze - base_bronze) * (0.65F * promotion);
  const float width = ballista ? 0.29F : 0.42F;
  const float deck = ballista ? 0.15F : 0.23F;
  auto box =
      [&](const QVector3D& position, const QVector3D& size, const QVector3D& color) {
        auto m = ctx.model;
        m.translate(position);
        m.scale(size);
        out.mesh(cube, m, color, white, 1.0F);
      };
  for (float side : {-1.0F, 1.0F}) {

    box({side * (width + 0.048F), deck, 0.0F}, {0.009F, 0.040F, 0.27F}, team * 0.65F);
    for (float z : {-0.28F, 0.0F, 0.28F}) {
      box({side * width, deck, z}, {0.055F, 0.057F, 0.020F}, bronze);
      auto rivet = ctx.model;
      rivet.translate(side * (width + 0.06F), deck, z);
      rivet.scale(0.014F);
      out.mesh(get_unit_sphere(5, 8), rivet, bronze * 1.12F, white, 1.0F);
    }
  }

  // The standard rises as the side shields unfold. Keep all moving parts
  // on the outer frame, clear of the winding arms and projectile.
  const float top = (ballista ? 0.86F : 1.08F) + promotion * 0.30F;
  if (promotion > 0.0F) {
    for (const float side : {-1.0F, 1.0F}) {
      // Seat the ballista shield on its axle cap, clear of the rolling spokes.
      const float mount = ballista ? .421F : width + .068F;
      auto shield = ctx.model;
      shield.translate(side * mount, deck + .065F * promotion, ballista ? .02F : 0.F);
      shield.rotate(90.0F, 0.0F, 0.0F, 1.0F);
      auto disc = [&](float offset, float radius, const QVector3D& color) {
        auto layer = shield;
        layer.translate(0.0F, -side * offset, 0.0F);
        // The unit cylinder expects the handedness of cylinder_between.
        layer.scale(radius * promotion, -.019F, radius * promotion);
        out.mesh(get_unit_cylinder(16), layer, color, white, 1.0F);
      };
      disc(0.0F, 0.178F, bronze);
      disc(0.014F, 0.145F, team * 0.78F);
      auto boss = shield;
      boss.translate(0.F, -side * .023F, 0.F);
      boss.scale(.058F * promotion, .027F * promotion, .058F * promotion);
      out.mesh(get_unit_sphere(6, 10), boss, bronze * 1.06F, white);

      // Swept tapered eagle-wing blades flanking the standard finial.
      for (int i = 0; i < 3; ++i) {
        const float row = static_cast<float>(i);
        const float span = 0.138F - 0.022F * row;
        const QVector3D root(-width, top + (0.045F - 0.028F * row) * promotion, 0.32F);
        const QVector3D tip(-width + side * span * promotion,
                            top + (0.105F - 0.032F * row) * promotion,
                            0.32F);
        out.mesh(get_unit_tapered_cylinder(1.F, .24F, 8),
                 ctx.model * Render::Geom::cylinder_between(
                                 root, tip, (0.014F - 0.002F * row) * promotion),
                 bronze * 1.04F,
                 white,
                 1.0F);
      }
      // Gilded finials on the banner crossbar ends.
      auto tip_knob = ctx.model;
      tip_knob.translate(-width + side * 0.142F, top - 0.04F, 0.32F);
      tip_knob.scale(0.018F * promotion);
      out.mesh(get_unit_sphere(5, 8), tip_knob, bronze * 1.08F, white, 1.0F);
    }
  }
  const QVector3D foot(-width, deck, 0.32F);
  const QVector3D crown(-width, top, 0.32F);
  out.mesh(get_unit_cylinder(12),
           ctx.model * Render::Geom::cylinder_between(foot, crown, 0.012F),
           bronze,
           white,
           1.0F);
  box({-width, top - 0.04F, 0.32F}, {0.13F, 0.012F, 0.014F}, bronze);
  auto finial = ctx.model;
  finial.translate(crown);
  finial.translate(0.0F, 0.057F * promotion, 0.0F);
  finial.scale(0.025F + 0.026F * promotion,
               0.04F + 0.045F * promotion,
               0.025F + 0.035F * promotion);
  out.mesh(get_unit_sphere(6, 10), finial, bronze, white, 1.0F);
  const float seed =
      ctx.entity != nullptr ? static_cast<float>(ctx.entity->get_id() % 31U) : 0.0F;
  for (int strip = 0; strip < 5; ++strip) {
    const float down = static_cast<float>(strip) * 0.041F;
    const float wave =
        std::sin(ctx.animation_time * 2.4F + seed - down * 12.0F) * down * 0.16F;
    box({-width, top - 0.07F - down, 0.32F + wave}, {0.105F, 0.023F, 0.005F}, team);
    for (float edge : {-1.0F, 1.0F}) {
      box({-width + edge * 0.10F, top - 0.07F - down, 0.32F + wave},
          {0.008F, 0.023F, 0.006F},
          bronze);
    }
    if (strip == 4) {
      box({-width, top - 0.09F - down, 0.32F + wave}, {0.105F, 0.008F, 0.006F}, bronze);
    }
  }
  auto badge = ctx.model;
  badge.translate(-width,
                  top - 0.15F,
                  0.32F + std::sin(ctx.animation_time * 2.4F + seed - 0.08F * 12.0F) *
                              0.08F * 0.16F);
  badge.scale(0.034F, 0.043F, 0.009F);
  out.mesh(get_unit_sphere(6, 10), badge, bronze, white, 1.0F);
}

auto resolve_siege_wreck(const DrawContext& ctx,
                         Animation::SiegeWreckKind kind) -> SiegeWreckState {
  SiegeWreckState wreck;
  if (ctx.entity == nullptr || ctx.world == nullptr) {
    return wreck;
  }
  auto const id = ctx.entity->get_id();
  auto const* unit = ctx.world->try_get<Engine::Core::UnitComponent>(id);
  auto const* death = ctx.world->try_get<Engine::Core::DeathAnimationComponent>(id);
  if (death == nullptr && (unit == nullptr || unit->health > 0)) {
    return wreck;
  }
  wreck.destroyed = true;
  float collapse = 1.0F;
  if (death != nullptr) {
    if (death->state == Engine::Core::DeathSequenceState::Dying) {
      collapse = death->state_duration > 0.0F
                     ? std::clamp(death->state_time / death->state_duration, 0.0F, 1.0F)
                     : 1.0F;
    }
    wreck.sink = Engine::Core::death_sink_progress(*death);
    wreck.elapsed = Engine::Core::death_sequence_elapsed(*death);
  } else {
    wreck.elapsed = Animation::k_siege_wreck_collapse_seconds;
  }
  wreck.pose = Animation::resolve_siege_wreck_pose(kind, collapse, id);
  return wreck;
}

void apply_siege_wreck(QMatrix4x4& model,
                       const SiegeWreckState& wreck,
                       float half_width,
                       float sink_depth) {
  if (!wreck.destroyed) {
    return;
  }
  float const pivot_x = wreck.pose.side * half_width;
  model.translate(0.0F, -(wreck.pose.drop + wreck.sink * sink_depth), 0.0F);
  model.translate(pivot_x, 0.0F, 0.0F);
  model.rotate(-wreck.pose.roll_degrees, 0.0F, 0.0F, 1.0F);
  model.translate(-pivot_x, 0.0F, 0.0F);
  model.rotate(wreck.pose.pitch_degrees, 1.0F, 0.0F, 0.0F);
}

auto siege_charred(const QVector3D& color, const SiegeWreckState& wreck) -> QVector3D {
  if (!wreck.destroyed) {
    return color;
  }
  QVector3D const soot(0.09F, 0.08F, 0.07F);
  return color + (soot - color) * wreck.pose.char_amount;
}

namespace {

constexpr float k_siege_engine_sink_depth = 1.8F;
constexpr float k_siege_crew_sink_depth = 0.6F;

} // namespace

void register_siege_renderer_variant(EntityRendererRegistry& registry,
                                     const SiegeRendererConfig& config) {
  struct History {
    std::unordered_map<std::uint64_t, SiegeTravelState> travel;
    float last_sweep{0.0F};
  };
  registry.register_renderer(
      std::string(config.renderer_key),
      [config, history = std::make_shared<History>()](const DrawContext& ctx,
                                                      ISubmitter& out) {
        auto& travel = history->travel;
        auto& last_sweep = history->last_sweep;
        Mesh* unit = get_unit_cube();
        Texture* white = nullptr;

        if (ctx.resources != nullptr) {
          unit = ctx.resources->unit();
          white = ctx.resources->white();
        }
        if (auto* scene_renderer =
                dynamic_cast<FrameSubmitter*>(out.unwrap_submitter())) {
          unit = scene_renderer->get_mesh_cube();
          white = scene_renderer->get_white_texture();
        }

        if (unit == nullptr) {
          return;
        }

        QVector3D team_color = config.default_team;
        if (ctx.entity != nullptr) {
          if (ctx.entity->get_component<Engine::Core::RenderableComponent>() !=
              nullptr) {
            team_color = Render::entity_color(*ctx.entity);
          }
        }

        if (ctx.animation_time < last_sweep) {
          travel.clear();
          last_sweep = ctx.animation_time;
        }
        if (ctx.animation_time - last_sweep > 10.0F) {
          std::erase_if(travel, [&](const auto& item) {
            return ctx.animation_time - item.second.time > 30.0F;
          });
          last_sweep = ctx.animation_time;
        }
        SiegeTravelState transient;
        auto& state = ctx.entity != nullptr && should_persist_animation_state(ctx)
                          ? travel[ctx.entity->get_id()]
                          : transient;
        const bool ballista = config.renderer_key.ends_with("ballista");
        DrawContext presentation = ctx;
        presentation.model.scale(ballista ? 1.35F : 1.20F);
        const auto motion = siege_motion(
            presentation, state, ballista ? 0.155F : 0.21F, ballista ? 0.355F : 0.57F);
        auto const wreck =
            resolve_siege_wreck(ctx,
                                ballista ? Animation::SiegeWreckKind::Ballista
                                         : Animation::SiegeWreckKind::Catapult);
        apply_siege_wreck(presentation.model,
                          wreck,
                          ballista ? 0.355F : 0.57F,
                          k_siege_engine_sink_depth);
        team_color = siege_charred(team_color, wreck);
        config.draw_body(presentation, out, unit, white, team_color, motion);

        SiegeCrewFrame crew_frame{};
        crew_frame.ballista = ballista;
        crew_frame.engine_scale = presentation.model.column(0).toVector3D().length();
        crew_frame.travelled = state.travelled;
        crew_frame.movement = motion.movement;
        crew_frame.destroyed = wreck.destroyed;
        crew_frame.destroyed_elapsed = wreck.elapsed;
        crew_frame.sink_offset = wreck.sink * k_siege_crew_sink_depth;
        if (ctx.entity != nullptr && ctx.world != nullptr) {
          using Loading = Engine::Core::CatapultLoadingComponent;
          if (const auto* loading = ctx.world->try_get<Loading>(ctx.entity->get_id())) {
            crew_frame.loading = loading->state == Loading::LoadingState::Loading ||
                                 loading->state == Loading::LoadingState::ReadyToFire;
            crew_frame.firing = loading->state == Loading::LoadingState::Firing;
            crew_frame.loading_time = loading->loading_time;
            crew_frame.loading_progress =
                crew_frame.firing ? 1.0F : loading->get_loading_progress();
          }
        }
        advance_siege_crew(state.crew, crew_frame, ctx.animation_time);
        submit_siege_crew(ctx,
                          out,
                          state.crew,
                          crew_frame,
                          config.renderer_key.find("carthage") !=
                              std::string_view::npos);
      });
}

} // namespace Render::GL
