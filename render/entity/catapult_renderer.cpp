#include "render/entity/catapult_renderer.h"

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>

#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/systems/nation_id.h"
#include "game/systems/projectile_kind.h"
#include "render/entity/nations/carthage/catapult_renderer.h"
#include "render/entity/nations/roman/catapult_renderer.h"
#include "render/entity/nations/siege_anim_types.h"
#include "render/entity/registry.h"
#include "render/entity/siege_renderer_common.h"
#include "render/frame/draw_resources.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/submitter.h"
#include "render/geom/primitives.h"
#include "render/geom/stone.h"
#include "render/geom/transforms.h"
#include "render/math/math_utils.h"

namespace Render::GL {
namespace {

using Render::Geom::clamp_vec_01;
using Render::Geom::cylinder_between;

struct CatapultStyle {
  std::string_view key;
  QVector3D default_team;
  QVector3D wood_frame;
  QVector3D wood_dark;
  QVector3D wood_light;
  QVector3D metal_iron;
  QVector3D metal_bronze;
  QVector3D rope;
  QVector3D leather;
  float frame_y;
  float crossbar_z;
  float rail_depth;
  float axle_y;
  float axle_z;
  float axle_radius;
  bool bronze_trim;
  QVector3D stone{0.55F, 0.52F, 0.48F};
};

constexpr CatapultStyle k_roman{
    .key = "troops/roman/catapult",
    .default_team = {0.8F, 0.2F, 0.2F},
    .wood_frame = {0.45F, 0.32F, 0.18F},
    .wood_dark = {0.32F, 0.22F, 0.12F},
    .wood_light = {0.55F, 0.40F, 0.25F},
    .metal_iron = {0.38F, 0.36F, 0.34F},
    .metal_bronze = {0.72F, 0.52F, 0.30F},
    .rope = {0.62F, 0.55F, 0.42F},
    .leather = {0.42F, 0.30F, 0.20F},
    .frame_y = 0.22F,
    .crossbar_z = 0.35F,
    .rail_depth = 0.38F,
    .axle_y = 0.20F,
    .axle_z = 0.30F,
    .axle_radius = 0.025F,
    .bronze_trim = false,
};

constexpr CatapultStyle k_carthage{
    .key = "troops/carthage/catapult",
    .default_team = {0.4F, 0.2F, 0.6F},
    .wood_frame = {0.52F, 0.35F, 0.22F},
    .wood_dark = {0.38F, 0.25F, 0.15F},
    .wood_light = {0.60F, 0.45F, 0.30F},
    .metal_iron = {0.35F, 0.33F, 0.32F},
    .metal_bronze = {0.70F, 0.50F, 0.28F},
    .rope = {0.58F, 0.50F, 0.38F},
    .leather = {0.48F, 0.35F, 0.22F},
    .frame_y = 0.24F,
    .crossbar_z = 0.38F,
    .rail_depth = 0.42F,
    .axle_y = 0.22F,
    .axle_z = 0.32F,
    .axle_radius = 0.028F,
    .bronze_trim = true,
};

constexpr float k_rad_to_deg = 180.0F / std::numbers::pi_v<float>;
constexpr float k_pivot_y = 0.345F;
constexpr float k_pivot_z = 0.10F;
constexpr float k_arm_length = 0.72F;
constexpr float k_arm_rest_rad = 1.05F;
constexpr float k_arm_cocked_rad = 2.85F;

inline auto k_buffer_end(float side) -> QVector3D {
  return {side * 0.245F, 0.79F, -0.20F};
}

inline auto arm_swing_rad(const CatapultAnimContext& anim_ctx) -> float {
  switch (anim_ctx.state) {
  case CatapultAnimState::Loading:
    return k_arm_rest_rad + ((k_arm_cocked_rad - k_arm_rest_rad) *
                             siege_winding(anim_ctx.loading_progress));
  case CatapultAnimState::Firing:
    return k_arm_cocked_rad -
           ((k_arm_cocked_rad - k_arm_rest_rad) *
            siege_release(anim_ctx.firing_progress)) +
           0.075F * std::sin(anim_ctx.firing_progress * 22.0F) *
               siege_release(anim_ctx.firing_progress) *
               std::exp(-anim_ctx.firing_progress * 5.0F) *
               (1.0F - anim_ctx.firing_progress);
  case CatapultAnimState::Idle:
  case CatapultAnimState::Resetting:
    break;
  }

  return k_arm_rest_rad + 0.07F * std::max(0.0F, anim_ctx.sway);
}

inline auto
get_anim_context(const Engine::Core::Entity* entity) -> CatapultAnimContext {
  CatapultAnimContext ctx;
  if (entity == nullptr) {
    return ctx;
  }

  const auto* loading = entity->get_component<Engine::Core::CatapultLoadingComponent>();
  if (loading == nullptr) {
    return ctx;
  }

  ctx.incendiary_round =
      Game::Systems::is_incendiary_projectile_kind(loading->loaded_projectile_kind);

  switch (loading->state) {
  case Engine::Core::CatapultLoadingComponent::LoadingState::Idle:
    ctx.state = CatapultAnimState::Idle;
    ctx.show_stone = false;
    break;
  case Engine::Core::CatapultLoadingComponent::LoadingState::Loading:
    ctx.state = CatapultAnimState::Loading;
    ctx.loading_progress = loading->get_loading_progress();
    ctx.show_stone = ctx.loading_progress > 0.72F;
    break;
  case Engine::Core::CatapultLoadingComponent::LoadingState::ReadyToFire:
    ctx.state = CatapultAnimState::Firing;
    ctx.loading_progress = 1.0F;
    ctx.firing_progress = 0.0F;
    ctx.show_stone = true;
    break;
  case Engine::Core::CatapultLoadingComponent::LoadingState::Firing:
    ctx.state = CatapultAnimState::Firing;
    ctx.firing_progress = loading->get_firing_progress();
    ctx.show_stone = false;
    break;
  }

  return ctx;
}

inline void draw_box(ISubmitter& out,
                     Mesh* unit,
                     Texture* white,
                     const QMatrix4x4& model,
                     const QVector3D& pos,
                     const QVector3D& size,
                     const QVector3D& color) {
  QMatrix4x4 m = model;
  m.translate(pos);
  m.scale(size);
  out.mesh(unit, m, color, white, 1.0F);
}

inline void draw_cyl(ISubmitter& out,
                     const QMatrix4x4& model,
                     const QVector3D& a,
                     const QVector3D& b,
                     float r,
                     const QVector3D& color,
                     Texture* white) {
  out.mesh(get_unit_cylinder(), model * cylinder_between(a, b, r), color, white, 1.0F);
}

void draw_base_frame(const DrawContext& p,
                     ISubmitter& out,
                     Mesh* unit,
                     Texture* white,
                     const CatapultStyle& c) {
  for (float end : {-1.0F, 1.0F}) {
    draw_box(out,
             unit,
             white,
             p.model,
             {0.0F, c.frame_y, end * c.crossbar_z},
             {0.52F, 0.06F, 0.06F},
             c.wood_dark);
  }
  for (float side : {-1.0F, 1.0F}) {
    draw_box(out,
             unit,
             white,
             p.model,
             {side * 0.42F, c.frame_y, 0.0F},
             {0.06F, 0.06F, c.rail_depth},
             c.wood_frame);
  }
  if (c.bronze_trim) {
    for (float side : {-1.0F, 1.0F}) {
      draw_box(out,
               unit,
               white,
               p.model,
               {side * 0.42F, 0.28F, 0.0F},
               {0.08F, 0.03F, 0.44F},
               c.metal_bronze);
    }
  }
  for (float side : {-1.0F, 1.0F}) {
    draw_cyl(out,
             p.model,
             {side * 0.38F, c.axle_y, -c.axle_z},
             {side * 0.38F, c.axle_y, c.axle_z},
             c.axle_radius,
             c.wood_dark,
             white);
  }
}

void draw_wheels(const DrawContext& p,
                 ISubmitter& out,
                 Texture* white,
                 const CatapultStyle& c,
                 const SiegeMotion& motion) {
  for (float z : {-0.25F, 0.25F}) {
    draw_siege_wheel(out,
                     white,
                     p.model,
                     {-0.57F, 0.21F, z},
                     0.21F,
                     motion.left_roll,
                     c.wood_light,
                     c.metal_iron,
                     c.metal_bronze);
    draw_siege_wheel(out,
                     white,
                     p.model,
                     {0.57F, 0.21F, z},
                     0.21F,
                     motion.right_roll,
                     c.wood_light,
                     c.metal_iron,
                     c.metal_bronze);
    draw_cyl(out,
             p.model,
             {-0.60F, 0.21F, z},
             {0.60F, 0.21F, z},
             0.027F,
             c.metal_iron,
             white);
  }
}

void draw_torsion_mechanism(const DrawContext& p,
                            ISubmitter& out,
                            Mesh* unit,
                            Texture* white,
                            const CatapultStyle& c) {

  draw_box(out,
           unit,
           white,
           p.model,
           QVector3D(-0.235F, 0.33F, k_pivot_z),
           QVector3D(0.040F, 0.135F, 0.115F),
           c.wood_dark);
  draw_box(out,
           unit,
           white,
           p.model,
           QVector3D(0.235F, 0.33F, k_pivot_z),
           QVector3D(0.040F, 0.135F, 0.115F),
           c.wood_dark);

  draw_cyl(out,
           p.model,
           QVector3D(-0.19F, k_pivot_y, k_pivot_z),
           QVector3D(0.19F, k_pivot_y, k_pivot_z),
           0.076F,
           c.rope,
           white);
  for (int wrap = 0; wrap < 4; ++wrap) {
    float const x = -0.135F + (static_cast<float>(wrap) * 0.09F);
    draw_cyl(out,
             p.model,
             QVector3D(x - 0.012F, k_pivot_y, k_pivot_z),
             QVector3D(x + 0.012F, k_pivot_y, k_pivot_z),
             0.082F,
             c.leather,
             white);
  }

  draw_cyl(out,
           p.model,
           QVector3D(-0.225F, k_pivot_y, k_pivot_z),
           QVector3D(-0.185F, k_pivot_y, k_pivot_z),
           0.094F,
           c.metal_bronze,
           white);
  draw_cyl(out,
           p.model,
           QVector3D(0.185F, k_pivot_y, k_pivot_z),
           QVector3D(0.225F, k_pivot_y, k_pivot_z),
           0.094F,
           c.metal_bronze,
           white);
}

void draw_stanchions(const DrawContext& p,
                     ISubmitter& out,
                     Texture* white,
                     const CatapultStyle& c) {

  draw_cyl(out,
           p.model,
           QVector3D(-0.245F, 0.24F, 0.12F),
           k_buffer_end(-1.0F),
           0.040F,
           c.wood_frame,
           white);
  draw_cyl(out,
           p.model,
           QVector3D(0.245F, 0.24F, 0.12F),
           k_buffer_end(1.0F),
           0.040F,
           c.wood_frame,
           white);

  draw_cyl(out,
           p.model,
           QVector3D(-0.245F, 0.26F, -0.30F),
           k_buffer_end(-1.0F),
           0.026F,
           c.wood_dark,
           white);
  draw_cyl(out,
           p.model,
           QVector3D(0.245F, 0.26F, -0.30F),
           k_buffer_end(1.0F),
           0.026F,
           c.wood_dark,
           white);

  QVector3D const buffer_left = k_buffer_end(-1.0F);
  QVector3D const buffer_right = k_buffer_end(1.0F);
  draw_cyl(out, p.model, buffer_left, buffer_right, 0.036F, c.wood_dark, white);
  draw_cyl(out,
           p.model,
           QVector3D(buffer_left.x() * 0.74F, buffer_left.y(), buffer_left.z()),
           QVector3D(buffer_right.x() * 0.74F, buffer_right.y(), buffer_right.z()),
           0.062F,
           c.leather,
           white);
}

void draw_throwing_arm(const DrawContext& p,
                       ISubmitter& out,
                       Mesh* unit,
                       Texture* white,
                       const CatapultStyle& c,
                       const CatapultAnimContext& anim_ctx) {

  float const arm_angle = arm_swing_rad(anim_ctx);

  QMatrix4x4 arm_matrix = p.model;
  arm_matrix.translate(0.0F, k_pivot_y, k_pivot_z);
  arm_matrix.rotate(arm_angle * k_rad_to_deg, 1.0F, 0.0F, 0.0F);

  draw_cyl(out,
           arm_matrix,
           QVector3D(0.0F, 0.0F, 0.14F),
           QVector3D(0.0F, 0.0F, -k_arm_length),
           0.050F,
           c.wood_frame,
           white);
  draw_cyl(out,
           arm_matrix,
           QVector3D(0.0F, 0.0F, -k_arm_length * 0.55F),
           QVector3D(0.0F, 0.0F, -k_arm_length),
           0.038F,
           c.wood_light,
           white);

  for (int band = 0; band < 3; ++band) {
    float const z = -0.10F - (static_cast<float>(band) * 0.22F);
    draw_cyl(out,
             arm_matrix,
             QVector3D(0.0F, 0.0F, z - 0.014F),
             QVector3D(0.0F, 0.0F, z + 0.014F),
             0.054F,
             c.metal_iron,
             white);
  }

  QMatrix4x4 bowl = arm_matrix;
  bowl.translate(0.0F, 0.052F, -k_arm_length + 0.03F);
  bowl.scale(0.115F, 0.062F, 0.115F);
  out.mesh(get_unit_sphere(), bowl, c.leather, white, 1.0F);

  draw_cyl(out,
           arm_matrix,
           QVector3D(-0.11F, 0.052F, -k_arm_length + 0.03F),
           QVector3D(0.11F, 0.052F, -k_arm_length + 0.03F),
           0.016F,
           c.rope,
           white);

  if (anim_ctx.show_stone) {
    QVector3D const seat(0.0F, 0.115F, -k_arm_length + 0.03F);
    float const stone_scale = 0.085F;

    QMatrix4x4 stone_matrix = arm_matrix;
    stone_matrix.translate(seat);
    stone_matrix.rotate(37.0F, QVector3D(0.4F, 1.0F, 0.3F).normalized());
    stone_matrix.scale(stone_scale, stone_scale, stone_scale);

    QVector3D const round_color =
        anim_ctx.incendiary_round ? QVector3D(0.22F, 0.17F, 0.15F) : c.stone;
    out.mesh(Render::Geom::Stone::get(), stone_matrix, round_color, white, 1.0F);

    if (anim_ctx.incendiary_round) {
      for (int wrap = 0; wrap < 3; ++wrap) {
        float const offset = (static_cast<float>(wrap) - 1.0F) * 0.035F;
        draw_cyl(out,
                 arm_matrix,
                 seat + QVector3D(-0.085F, offset * 0.6F, offset),
                 seat + QVector3D(0.085F, offset * 0.6F, offset),
                 0.016F,
                 c.leather,
                 white);
      }

      auto* scene_renderer = dynamic_cast<FrameSubmitter*>(out.unwrap_submitter());
      if (scene_renderer != nullptr) {
        QVector3D const flame_origin =
            (arm_matrix * QVector4D(seat, 1.0F)).toVector3D();
        float const phase = scene_renderer->get_animation_time();
        scene_renderer->fireball(
            flame_origin, QVector3D(0.95F, 0.30F, 0.05F), 0.115F, 1.05F, phase);
        scene_renderer->fireball(flame_origin + QVector3D(0.0F, 0.055F, 0.0F),
                                 QVector3D(1.0F, 0.68F, 0.20F),
                                 0.062F,
                                 1.35F,
                                 phase * 1.31F + 1.7F);
      }
    }
  }
}

void draw_decorations(const DrawContext& p,
                      ISubmitter& out,
                      Mesh* unit,
                      Texture* white,
                      const CatapultStyle& c) {
  draw_box(out,
           unit,
           white,
           p.model,
           {0.0F, 0.72F, -0.12F},
           {0.04F, c.bronze_trim ? 0.08F : 0.06F, 0.02F},
           c.metal_bronze);
  if (c.bronze_trim) {
    draw_box(out,
             unit,
             white,
             p.model,
             {0.0F, 0.78F, -0.12F},
             {0.06F, 0.02F, 0.02F},
             c.metal_bronze);
  }
  const float x = c.bronze_trim ? 0.57F : 0.52F;
  const float z = c.bronze_trim ? 0.35F : 0.32F;
  const float width = c.bronze_trim ? 0.05F : 0.04F;
  for (float end : {-1.0F, 1.0F}) {
    for (float side : {-1.0F, 1.0F}) {
      draw_box(out,
               unit,
               white,
               p.model,
               {side * x, c.axle_y, end * z},
               {width, width, width},
               c.bronze_trim ? c.metal_bronze : c.metal_iron);
    }
  }
}

void draw_windlass(const DrawContext& p,
                   ISubmitter& out,
                   Texture* white,
                   const CatapultStyle& c,
                   const CatapultAnimContext& anim_ctx) {
  const float winding = anim_ctx.state == CatapultAnimState::Loading
                            ? siege_winding(anim_ctx.loading_progress)
                        : anim_ctx.state == CatapultAnimState::Firing
                            ? 1.0F - siege_release(anim_ctx.firing_progress)
                            : 0.0F;
  const float crank = winding * 6.0F * std::numbers::pi_v<float>;
  draw_cyl(out,
           p.model,
           {-0.25F, 0.25F, 0.34F},
           {0.25F, 0.25F, 0.34F},
           0.045F,
           c.wood_frame,
           white);
  for (int wrap = 0; wrap < 7; ++wrap) {
    const float x = -0.12F + static_cast<float>(wrap) * 0.04F;
    draw_cyl(out,
             p.model,
             {x - 0.012F, 0.25F, 0.34F},
             {x + 0.012F, 0.25F, 0.34F},
             0.055F,
             c.rope,
             white);
  }
  for (float side : {-1.0F, 1.0F}) {
    const QVector3D hub(side * 0.27F, 0.25F, 0.34F);
    const QVector3D grip =
        hub +
        QVector3D(0, std::cos(crank) * side * 0.11F, std::sin(crank) * side * 0.11F);
    draw_cyl(out, p.model, hub, grip, 0.018F, c.metal_bronze, white);
    draw_cyl(out,
             p.model,
             grip,
             grip + QVector3D(side * 0.06F, 0, 0),
             0.023F,
             c.wood_dark,
             white);
  }
  if (anim_ctx.state == CatapultAnimState::Loading ||
      (anim_ctx.state == CatapultAnimState::Firing &&
       anim_ctx.firing_progress == 0.0F)) {
    const float angle = arm_swing_rad(anim_ctx);
    const QVector3D anchor(0,
                           k_pivot_y + std::sin(angle) * k_arm_length * 0.7F,
                           k_pivot_z - std::cos(angle) * k_arm_length * 0.7F);
    draw_cyl(out, p.model, {0, 0.29F, 0.34F}, anchor, 0.012F, c.rope, white);
  }
}

template <const CatapultStyle& palette>
void draw_catapult_body(const DrawContext& p,
                        ISubmitter& out,
                        Mesh* unit_cube,
                        Texture* white_tex,
                        const QVector3D& team_color,
                        const SiegeMotion& motion) {
  auto anim_ctx = get_anim_context(p.entity);
  anim_ctx.sway = motion.jolt;

  DrawContext body = p;
  auto carriage_motion = motion;
  carriage_motion.recoil *= 1.6F;
  body.model = siege_body_model(p, carriage_motion);
  draw_base_frame(body, out, unit_cube, white_tex, palette);
  draw_wheels(p, out, white_tex, palette, motion);
  draw_torsion_mechanism(body, out, unit_cube, white_tex, palette);
  draw_stanchions(body, out, white_tex, palette);
  draw_throwing_arm(body, out, unit_cube, white_tex, palette, anim_ctx);
  draw_windlass(body, out, white_tex, palette, anim_ctx);
  draw_decorations(body, out, unit_cube, white_tex, palette);
  draw_siege_regalia(body,
                     out,
                     unit_cube,
                     white_tex,
                     clamp_vec_01(team_color),
                     palette.metal_bronze,
                     false);
  for (float side : {-1.0F, 1.0F}) {
    draw_cyl(out,
             body.model,
             {side * 0.42F, 0.28F, 0.32F},
             {side * 0.245F, 0.79F, -0.20F},
             0.035F,
             palette.wood_dark,
             white_tex);
    draw_cyl(out,
             body.model,
             {side * 0.245F, 0.74F, -0.20F},
             {side * 0.245F, 0.82F, -0.20F},
             0.052F,
             palette.metal_bronze,
             white_tex);
  }
}

template <const CatapultStyle& style>
void register_variant(EntityRendererRegistry& registry) {
  register_siege_renderer_variant(
      registry,
      SiegeRendererConfig{.renderer_key = style.key,
                          .default_team = style.default_team,
                          .draw_body = &draw_catapult_body<style>});
}

} // namespace

void Roman::register_catapult_renderer(EntityRendererRegistry& registry) {
  register_variant<k_roman>(registry);
}

void Carthage::register_catapult_renderer(EntityRendererRegistry& registry) {
  register_variant<k_carthage>(registry);
}

void register_catapult_renderer(EntityRendererRegistry& registry) {

  Roman::register_catapult_renderer(registry);
  Carthage::register_catapult_renderer(registry);

  registry.register_renderer(
      "catapult", [&registry](const DrawContext& p, ISubmitter& out) {
        if (p.entity == nullptr) {
          return;
        }

        auto* unit = p.entity->get_component<Engine::Core::UnitComponent>();
        if (unit == nullptr) {
          return;
        }

        const auto& style =
            unit->nation_id == Game::Systems::NationID::Carthage ? k_carthage : k_roman;
        auto renderer = registry.get(style.key);
        if (renderer) {
          renderer(p, out);
        }
      });
}

} // namespace Render::GL
