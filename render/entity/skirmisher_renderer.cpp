#include "render/entity/skirmisher_renderer.h"

#include <QQuaternion>

#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <utility>
#include <vector>

#include "animation/clip_manifest.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/asset/humanoid_beard_mesh.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/skeleton_evaluator.h"
#include "render/creature/humanoid/runtime/style_palette.h"
#include "render/creature/humanoid/schema/humanoid_proportion_profiles.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/equipment/armor/allied_garments.h"
#include "render/equipment/armor/cloak_renderer.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/generated_equipment.h"
#include "render/equipment/oriented_archetype_utils.h"
#include "render/equipment/weapons/arrow_archetype_utils.h"
#include "render/equipment/weapons/shield_anchor.h"
#include "render/equipment/weapons/shield_renderer.h"
#include "render/equipment/weapons/weapon_forge.h"
#include "render/geom/garment_shell.h"
#include "render/geom/mesh.h"

namespace Render::GL {
namespace {
using Render::Humanoid::HumanoidBone;
constexpr std::uint8_t k_gear_roles = 9U;
constexpr std::uint8_t k_shield_roles = 17U;
constexpr std::uint8_t k_tunic_roles = 23U;
constexpr std::uint8_t k_slinger_tunic_roles = 17U;
constexpr std::uint8_t k_slinger_goatskin_roles =
    k_slinger_tunic_roles + static_cast<std::uint8_t>(k_allied_tunic_role_count);
enum GearColor : std::uint8_t {
  Linen,
  Leather,
  Fur,
  Dark,
  Ivory,
  Metal,
  TeamDye,
  Wood
};

auto parma_config() -> const ShieldRenderConfig& {
  static const ShieldRenderConfig config = [] {
    ShieldRenderConfig c;
    c.shield_radius = 0.108F;
    c.shield_color = {0.42F, 0.065F, 0.045F};
    c.trim_color = {0.72F, 0.55F, 0.29F};
    c.metal_color = {0.68F, 0.69F, 0.66F};
    c.dome_depth = 0.18F;
    return c;
  }();
  return config;
}

auto wolf_pelt() -> const RenderArchetype& {
  static const auto value = [] {
    std::vector<GeneratedEquipmentPrimitive> p{
        generated_ellipsoid({0.0F, 0.57F, -0.17F}, {1.04F, 0.67F, 1.12F}, Fur),
        generated_ellipsoid({0.0F, 0.96F, -0.24F}, {0.63F, 0.31F, 0.93F}, Dark),
        generated_ellipsoid({0.0F, 0.59F, 0.79F}, {0.58F, 0.30F, 0.70F}, Fur),
        generated_ellipsoid({0.0F, 0.43F, 1.15F}, {0.40F, 0.16F, 0.49F}, Linen),
        generated_ellipsoid({0.0F, 0.48F, 1.56F}, {0.27F, 0.17F, 0.16F}, Dark),
        generated_ellipsoid({0.0F, 0.30F, 1.09F}, {0.39F, 0.055F, 0.44F}, Dark),
        generated_ellipsoid({0.0F, -0.18F, -0.82F}, {1.02F, 0.86F, 0.43F}, Fur),
    };
    for (float side : {-1.0F, 1.0F}) {
      p.push_back(generated_cone(
          {side * 0.71F, 0.95F, -0.30F}, {side * 0.84F, 1.48F, -0.49F}, 0.27F, Fur));
      p.push_back(generated_cone(
          {side * 0.72F, 1.07F, -0.10F}, {side * 0.82F, 1.37F, -0.31F}, 0.13F, Dark));
      p.push_back(generated_ellipsoid(
          {side * 0.54F, 0.64F, 0.93F}, {0.18F, 0.105F, 0.10F}, Dark));
      p.push_back(generated_sphere({side * 0.55F, 0.65F, 1.01F}, 0.042F, Wood));
      p.push_back(generated_ellipsoid(
          {side * 0.59F, 0.79F, 0.83F}, {0.29F, 0.10F, 0.23F}, Fur));
      p.push_back(generated_ellipsoid(
          {side * 0.67F, 0.22F, 0.53F}, {0.32F, 0.28F, 0.44F}, Linen));
      p.push_back(generated_cone(
          {side * 0.30F, 0.30F, 1.26F}, {side * 0.28F, 0.10F, 1.29F}, 0.052F, Ivory));
      for (int i = 0; i < 3; ++i) {
        float const y = 0.17F - static_cast<float>(i) * 0.27F;
        p.push_back(generated_cone({side * 0.85F, y, -0.48F},
                                   {side * 1.10F, y - 0.36F, -0.63F},
                                   0.22F,
                                   i == 1 ? Linen : Fur));
      }
    }
    return build_generated_equipment_archetype("velites/wolf_pelt", p);
  }();
  return value;
}

// Rope tube along a path: parallel-transported rings, three shallow plies
// twisted along its length so it reads as cord rather than a smooth band.
auto make_cord_mesh(const std::vector<QVector3D>& path,
                    float radius,
                    float twist_rate) -> std::unique_ptr<Mesh> {
  constexpr int k_sides = 7;
  constexpr float k_two_pi = 2.0F * std::numbers::pi_v<float>;
  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;
  auto const count = static_cast<int>(path.size());
  QVector3D up(0.0F, 1.0F, 0.0F);
  float travelled = 0.0F;
  for (int i = 0; i < count; ++i) {
    QVector3D const ahead = path[static_cast<std::size_t>(std::min(i + 1, count - 1))];
    QVector3D const behind = path[static_cast<std::size_t>(std::max(i - 1, 0))];
    QVector3D const tangent = (ahead - behind).normalized();
    QVector3D side = QVector3D::crossProduct(tangent, up);
    if (side.lengthSquared() < 1.0e-6F) {
      side = QVector3D::crossProduct(tangent, QVector3D(1.0F, 0.0F, 0.0F));
    }
    side.normalize();
    up = QVector3D::crossProduct(side, tangent).normalized();
    if (i > 0) {
      travelled +=
          (path[static_cast<std::size_t>(i)] - path[static_cast<std::size_t>(i - 1)])
              .length();
    }
    for (int k = 0; k < k_sides; ++k) {
      float const a = k_two_pi * static_cast<float>(k) / static_cast<float>(k_sides);
      QVector3D const n = side * std::cos(a) + up * std::sin(a);
      float const ply = 1.0F + 0.16F * std::cos(3.0F * a + travelled * twist_rate);
      Vertex v{};
      QVector3D const pos = path[static_cast<std::size_t>(i)] + n * (radius * ply);
      v.position = {pos.x(), pos.y(), pos.z()};
      v.normal = {n.x(), n.y(), n.z()};
      v.tex_coord = {static_cast<float>(k) / static_cast<float>(k_sides), travelled};
      vertices.push_back(v);
    }
  }
  for (int i = 0; i + 1 < count; ++i) {
    for (int k = 0; k < k_sides; ++k) {
      auto const a = static_cast<unsigned int>(i * k_sides + k);
      auto const b = static_cast<unsigned int>(i * k_sides + (k + 1) % k_sides);
      auto const c = a + static_cast<unsigned int>(k_sides);
      auto const d = b + static_cast<unsigned int>(k_sides);
      indices.insert(indices.end(), {a, c, b, b, c, d});
    }
  }
  return std::make_unique<Mesh>(vertices, indices);
}

// Head-local sizes in the units of the slinger's head attachment frame:
// half-width and half-depth of the skull surface at height y.
auto head_surface(float y) -> std::pair<float, float> {
  float const t = std::clamp((y - 0.20F) / 0.38F, 0.0F, 1.6F);
  return {0.93F - 0.09F * t, 1.03F - 0.09F * t};
}

auto around_head(float angle, float y, float lift) -> QVector3D {
  auto const [w, d] = head_surface(y);
  // Angle 0 is the brow (+z), pi the nape.
  return {std::sin(angle) * (w + lift), y, std::cos(angle) * (d + lift) - 0.012F};
}

constexpr float k_knot_angle = std::numbers::pi_v<float> - 0.55F;
constexpr float k_cord_radius = 0.068F;

auto wound_sling_path() -> std::vector<QVector3D> {
  // Three hand-wound turns of the spare sling, rising from the brow, lower
  // at the nape than over the forehead, started and finished at the knot.
  constexpr float k_two_pi = 2.0F * std::numbers::pi_v<float>;
  constexpr int k_steps = 120;
  constexpr float k_turns = 3.0F;
  std::vector<QVector3D> path;
  path.reserve(k_steps + 1);
  for (int i = 0; i <= k_steps; ++i) {
    float const t = static_cast<float>(i) / static_cast<float>(k_steps);
    float const angle = k_knot_angle + k_two_pi * k_turns * t;
    float const y = 0.23F + 0.24F * t + 0.045F * std::cos(angle) +
                    0.012F * std::sin(angle * 5.0F + t * 9.0F);
    float const lift = 0.030F + 0.010F * std::sin(angle * 3.0F + t * 13.0F);
    path.push_back(around_head(angle, y, lift));
  }
  return path;
}

auto hanging_end_path(float sway, float length) -> std::vector<QVector3D> {
  // A loose end falling from the knot down the back of the head, bellying
  // out over the occiput and tucking in toward the nape.
  std::vector<QVector3D> path;
  QVector3D const knot = around_head(k_knot_angle + sway * 0.12F, 0.36F, 0.10F);
  constexpr int k_steps = 14;
  for (int i = 0; i <= k_steps; ++i) {
    float const t = static_cast<float>(i) / static_cast<float>(k_steps);
    float const drop = length * t;
    float const belly = 0.10F * std::sin(std::numbers::pi_v<float> * t);
    QVector3D const out =
        QVector3D(std::sin(k_knot_angle), 0.0F, std::cos(k_knot_angle));
    path.push_back(knot + QVector3D(sway * 0.10F * t, -drop, 0.0F) +
                   out * (belly - 0.12F * t * t));
  }
  return path;
}

auto slinger_headband() -> const RenderArchetype& {
  static const auto value = [] {
    // Close dark hair: a ridged cap kept inside the wound sling, and a back
    // shell set behind the ears that carries the hair down to the nape.
    static const auto hair = make_garment_shell({{0.20F, 0.93F, 1.03F},
                                                 {0.58F, 0.95F, 1.05F, -0.012F, 0.09F},
                                                 {0.91F, 0.80F, 0.88F, -0.015F, 0.11F},
                                                 {1.14F, 0.43F, 0.47F, -0.015F, 0.08F},
                                                 {1.25F, 0.05F, 0.05F, -0.015F}},
                                                28,
                                                3,
                                                true,
                                                9);
    static const auto back_hair =
        make_garment_shell({{-0.42F, 0.56F, 0.52F, -0.37F, 0.03F},
                            {-0.24F, 0.84F, 0.72F, -0.33F, 0.06F},
                            {0.02F, 0.97F, 0.82F, -0.29F, 0.045F},
                            {0.30F, 0.97F, 0.82F, -0.26F}},
                           28,
                           3,
                           false,
                           13);
    static const auto wrap = make_cord_mesh(wound_sling_path(), k_cord_radius, 34.0F);
    static const auto end_a =
        make_cord_mesh(hanging_end_path(-1.0F, 0.62F), 0.050F, 34.0F);
    static const auto end_b =
        make_cord_mesh(hanging_end_path(1.0F, 0.86F), 0.050F, 34.0F);
    RenderArchetypeBuilder builder{"slinger/headband"};
    builder.add_palette_mesh(hair.get(), QMatrix4x4{}, Dark);
    builder.add_palette_mesh(back_hair.get(), QMatrix4x4{}, Dark);
    builder.add_palette_mesh(wrap.get(), QMatrix4x4{}, TeamDye);
    builder.add_palette_mesh(end_a.get(), QMatrix4x4{}, TeamDye);
    builder.add_palette_mesh(end_b.get(), QMatrix4x4{}, TeamDye);

    std::vector<GeneratedEquipmentPrimitive> p;
    auto jitter = [](int i, float salt) {
      float const v = std::sin(static_cast<float>(i) * 12.9898F + salt) * 43758.547F;
      return v - std::floor(v);
    };
    // Hair pushed up and over the top turn of the cord, low and overlapping.
    for (int i = 0; i < 9; ++i) {
      float const angle =
          -1.25F + 2.5F * (static_cast<float>(i) + 0.3F * jitter(i, 1.0F)) / 8.0F;
      QVector3D const centre =
          around_head(angle, 0.63F + 0.03F * jitter(i, 2.0F), -0.03F);
      p.push_back(generated_ellipsoid(centre,
                                      QVector3D(0.21F, 0.085F, 0.19F) *
                                          (0.9F + 0.25F * jitter(i, 3.0F)),
                                      Dark));
    }
    // The knot, with frayed tufts where the two ends leave it.
    QVector3D const knot = around_head(k_knot_angle, 0.38F, 0.09F);
    p.push_back(generated_ellipsoid(knot, {0.12F, 0.10F, 0.11F}, TeamDye));
    p.push_back(generated_ellipsoid(around_head(k_knot_angle - 0.16F, 0.33F, 0.08F),
                                    {0.09F, 0.08F, 0.09F},
                                    TeamDye));
    for (float sway : {-1.0F, 1.0F}) {
      auto const end = hanging_end_path(sway, sway < 0.0F ? 0.62F : 0.86F).back();
      p.push_back(generated_cone(end + QVector3D(0.0F, 0.04F, 0.0F),
                                 end + QVector3D(sway * 0.02F, -0.13F, -0.01F),
                                 0.072F,
                                 TeamDye));
    }
    // The sling's cradle sits flat on the left temple with a stone in it.
    QVector3D const cradle = around_head(-1.15F, 0.36F, 0.09F);
    p.push_back(generated_ellipsoid(cradle, {0.11F, 0.19F, 0.20F}, Leather));
    p.push_back(generated_ellipsoid(
        around_head(-1.15F, 0.36F, 0.15F), {0.07F, 0.12F, 0.13F}, Dark));
    p.push_back(generated_sphere(around_head(-1.15F, 0.37F, 0.19F), 0.095F, Metal));
    for (auto const& primitive : p) {
      add_generated_equipment_primitive(builder, primitive);
    }
    return std::move(builder).build();
  }();
  return value;
}

auto hand_weapon(bool velites) -> const RenderArchetype& {
  static const auto sling = [] {
    // Finger loop at the fist, two pale cords and a broad leather cradle with
    // the stone in it, sized to read against the tunic at game zoom.
    std::vector<GeneratedEquipmentPrimitive> p{
        generated_sphere({0.0F, -0.012F, 0.0F}, 0.024F, Ivory),
        generated_ellipsoid({0.0F, -0.50F, 0.020F}, {0.078F, 0.054F, 0.032F}, Leather),
        generated_ellipsoid({0.0F, -0.50F, 0.044F}, {0.050F, 0.030F, 0.010F}, Dark),
        generated_sphere({0.0F, -0.492F, 0.046F}, 0.034F, Metal),
    };
    for (float side : {-1.0F, 1.0F}) {
      QVector3D const pinch(side * 0.010F, -0.02F, 0.0F);
      QVector3D const bend(side * 0.050F, -0.26F, 0.030F);
      QVector3D const cradle(side * 0.070F, -0.49F, 0.018F);
      p.push_back(generated_cylinder(pinch, bend, 0.013F, Ivory));
      p.push_back(generated_cylinder(bend, cradle, 0.013F, Ivory));
    }
    return build_generated_equipment_archetype("slinger/sling", p);
  }();
  // A finger-thick shaft with a throwing thong and a long thin iron head.
  static const ForgedWeapon javelin = [] {
    auto const round = [](float y, float radius) {
      return ForgeCut{{0.0F, y, 0.0F}, radius, radius};
    };
    WeaponForge forge{{0.0F, 0.0F, 1.0F}};
    forge.draw_out(Wood,
                   ForgeStock::Round,
                   {round(-0.55F, 0.008F), round(0.0F, 0.013F), round(0.58F, 0.011F)});
    forge.draw_out(Leather,
                   ForgeStock::Round,
                   {round(-0.060F, 0.014F),
                    round(-0.052F, 0.019F),
                    round(0.052F, 0.019F),
                    round(0.060F, 0.014F)});
    forge.draw_out(Metal,
                   ForgeStock::Round,
                   {round(0.53F, 0.018F),
                    round(0.60F, 0.013F),
                    round(0.74F, 0.010F),
                    round(0.80F, 0.004F)});
    forge.draw_out(Metal,
                   ForgeStock::Blade,
                   {{{0.0F, 0.715F, 0.0F}, 0.010F, 0.010F},
                    {{0.0F, 0.755F, 0.0F}, 0.027F, 0.010F},
                    {{0.0F, 0.810F, 0.0F}, 0.020F, 0.009F},
                    {{0.0F, 0.880F, 0.0F}, 0.0F, 0.0F}});
    return std::move(forge).finish("velites/javelin");
  }();
  return velites ? javelin.archetype : sling;
}

auto velites_field_gear() -> const RenderArchetype& {
  static const auto gear = [] {
    auto const& bind = Render::Humanoid::humanoid_bind_body_frames();
    QVector3D const chest = bind.torso.origin;
    QVector3D const waist = bind.waist.origin;
    RenderArchetypeBuilder builder{"velites/field_gear"};
    std::vector<GeneratedEquipmentPrimitive> p{
        generated_ellipsoid(
            waist + QVector3D(0.23F, -0.018F, 0.105F), {0.095F, 0.051F, 0.028F}, Dark),
        generated_box(waist + QVector3D(0.23F, -0.063F, 0.128F),
                      {0.014F, 0.040F, 0.008F},
                      Leather),
        generated_sphere(
            waist + QVector3D(0.23F, -0.073F, 0.140F), 0.012F, Metal, 1.0F, 3),
    };
    p.push_back(generated_ellipsoid(
        waist + QVector3D(0.23F, -0.075F, 0.06F), {0.100F, 0.120F, 0.065F}, Leather));

    for (int i = 0; i < 5; ++i) {
      float const x = 0.17F + static_cast<float>(i) * 0.029F;
      p.push_back(generated_cylinder(waist + QVector3D(x, -0.031F, 0.132F),
                                     waist + QVector3D(x + 0.005F, -0.044F, 0.132F),
                                     0.0025F,
                                     Linen));
    }
    p.push_back(generated_ellipsoid(
        chest + QVector3D(0.0F, -0.06F, -0.14F), {0.23F, 0.25F, 0.080F}, Fur));
    p.push_back(generated_ellipsoid(
        chest + QVector3D(0.0F, -0.035F, -0.20F), {0.105F, 0.23F, 0.026F}, Dark));
    for (float side : {-1.0F, 1.0F}) {
      p.push_back(generated_ellipsoid(chest + QVector3D(side * 0.17F, 0.08F, -0.015F),
                                      {0.14F, 0.080F, 0.17F},
                                      Fur));
      p.push_back(generated_ellipsoid(chest + QVector3D(side * 0.16F, -0.025F, 0.13F),
                                      {0.068F, 0.135F, 0.032F},
                                      Linen));
      p.push_back(generated_ellipsoid(chest + QVector3D(side * 0.17F, -0.16F, 0.13F),
                                      {0.060F, 0.045F, 0.036F},
                                      Fur));
      for (int i = 0; i < 5; ++i) {
        float const x = side * (0.035F + 0.041F * static_cast<float>(i));
        float const y = -0.23F + 0.025F * static_cast<float>(i);
        p.push_back(generated_cone(chest + QVector3D(x, y + 0.06F, -0.17F),
                                   chest + QVector3D(x * 1.13F, y - 0.055F, -0.19F),
                                   0.033F,
                                   i % 2 == 0 ? Fur : Linen));
      }
    }
    p.push_back(generated_cylinder(chest + QVector3D(-0.13F, 0.01F, 0.15F),
                                   chest + QVector3D(0.13F, 0.01F, 0.15F),
                                   0.010F,
                                   Leather));
    p.push_back(generated_sphere(
        chest + QVector3D(0.0F, 0.01F, 0.16F), 0.020F, Metal, 1.0F, 3));

    for (int i = 0; i < 3; ++i) {
      float const x = -0.08F + 0.040F * static_cast<float>(i);
      QVector3D const a = waist + QVector3D(x + 0.12F, -0.15F, -0.25F);
      QVector3D const b =
          chest + QVector3D(x - 0.12F, 0.40F + 0.035F * static_cast<float>(i), -0.26F);
      p.push_back(generated_cylinder(a, b, 0.011F, Wood));
      auto head = oriented_segment_transform(
          QMatrix4x4{}, b, (b - a).normalized() * 0.15F, QVector3D(0.0F, 0.0F, 1.0F));
      head.scale(0.027F, 1.0F, 0.027F);
      builder.add_palette_mesh(arrow_point_mesh(), head, Metal, nullptr, 1.0F, 3);
    }
    for (float y : {-0.08F, 0.10F}) {
      p.push_back(generated_cylinder(chest + QVector3D(-0.16F, y, -0.275F),
                                     chest + QVector3D(-0.035F, y, -0.275F),
                                     0.015F,
                                     Leather));
    }
    for (auto const& primitive : p) {
      add_generated_equipment_primitive(builder, primitive);
    }

    auto strap = [&](const QVector3D& a, const QVector3D& b, float half_width) {
      QMatrix4x4 model;
      model.translate((a + b) * 0.5F);
      model.rotate(
          QQuaternion::rotationTo(QVector3D(0.0F, 1.0F, 0.0F), (b - a).normalized()));
      model.scale(half_width, (b - a).length() * 0.5F, 0.006F);
      builder.add_palette_mesh(get_unit_cube(), model, Leather, nullptr, 1.0F, 1);
    };
    strap(chest + QVector3D(-0.17F, 0.08F, 0.155F),
          waist + QVector3D(0.19F, -0.015F, 0.155F),
          0.024F);
    strap(chest + QVector3D(-0.17F, 0.08F, -0.17F),
          waist + QVector3D(0.19F, -0.015F, -0.17F),
          0.024F);
    strap(chest + QVector3D(-0.17F, 0.08F, -0.17F),
          chest + QVector3D(-0.17F, 0.08F, 0.155F),
          0.024F);
    return std::move(builder).build();
  }();
  return gear;
}

auto slinger_waist_gear() -> const RenderArchetype& {
  static const auto gear = [] {
    // The stone bag rides the off-hand hip, clear of the throwing arm: a
    // slouched hide sack with a dark rolled lip and stones heaped in its mouth.
    std::array const bag{
        generated_ellipsoid(
            {-0.225F, -0.105F, 0.030F}, {0.094F, 0.130F, 0.082F}, Leather),
        generated_ellipsoid({-0.230F, -0.190F, 0.033F}, {0.084F, 0.066F, 0.074F}, Fur),
        generated_ellipsoid({-0.225F, -0.002F, 0.032F}, {0.086F, 0.030F, 0.078F}, Dark),
        generated_sphere({-0.246F, 0.022F, 0.056F}, 0.033F, Metal),
        generated_sphere({-0.200F, 0.024F, 0.018F}, 0.031F, Ivory),
        generated_sphere({-0.236F, 0.028F, 0.002F}, 0.028F, Metal),
    };
    RenderArchetypeBuilder builder{"slinger/waist_gear"};
    for (const auto& piece : bag) {
      add_generated_equipment_primitive(builder, piece);
    }
    return std::move(builder).build();
  }();
  return gear;
}

auto slinger_bag_strap() -> const RenderArchetype& {
  static const auto gear = [] {
    // Strap from the throwing shoulder across the chest to the bag's hip.
    auto const& bind = Render::Humanoid::humanoid_bind_body_frames();
    QVector3D const chest = bind.torso.origin;
    QVector3D const waist = bind.waist.origin;
    RenderArchetypeBuilder builder{"slinger/bag_strap"};
    auto strap = [&](const QVector3D& a, const QVector3D& b, float half_width) {
      QMatrix4x4 model;
      model.translate((a + b) * 0.5F);
      model.rotate(
          QQuaternion::rotationTo(QVector3D(0.0F, 1.0F, 0.0F), (b - a).normalized()));
      model.scale(half_width, (b - a).length() * 0.5F, 0.007F);
      builder.add_palette_mesh(get_unit_cube(), model, Dark, nullptr, 1.0F, 1);
    };
    // Only the chest run: the goatskin hides the back, and a strap carried
    // over the shoulder stands off the tunic like a wire frame from the side.
    strap(chest + QVector3D(0.15F, 0.10F, 0.150F),
          waist + QVector3D(-0.19F, -0.015F, 0.152F),
          0.022F);
    return std::move(builder).build();
  }();
  return gear;
}

auto goatskin_config() -> const CloakConfig& {
  static const CloakConfig config = [] {
    CloakConfig cfg;
    cfg.primary_color = {0.22F, 0.17F, 0.12F};
    cfg.trim_color = {0.22F, 0.17F, 0.12F};
    cfg.length_scale = 0.52F;
    cfg.width_scale = 0.84F;
    cfg.shoulder_anchor_up = 0.10F;
    cfg.show_clasp = false;
    return cfg;
  }();
  return config;
}

auto gear_attachment(const RenderArchetype& archetype,
                     HumanoidBone bone,
                     const QMatrix4x4& pose = {})
    -> Render::Creature::StaticAttachmentSpec {
  auto spec = Render::Equipment::build_static_attachment(
      {.archetype = &archetype,
       .socket_bone_index = static_cast<std::uint16_t>(bone),
       .unit_local_pose_at_bind = pose});
  for (std::uint8_t i = 0; i < 8U; ++i) {
    spec.palette_role_remap[i] = k_gear_roles + i;
  }
  return spec;
}

template <bool Velites>
auto fill_gear_colors(const void* raw,
                      QVector3D* out,
                      std::uint32_t count,
                      std::size_t max) -> std::uint32_t {
  constexpr std::size_t gear_role_count =
      Velites ? 18U : 8U + k_allied_tunic_role_count + k_cloak_role_count;
  if (raw == nullptr || count > max || max - count < gear_role_count) {
    return count;
  }
  auto const& p = static_cast<const HumanoidVariant*>(raw)->palette;
  std::array<QVector3D, 8> const colors{
      {Velites ? QVector3D(0.66F, 0.62F, 0.51F) : QVector3D(0.58F, 0.50F, 0.37F),
       p.leather,
       {0.34F, 0.36F, 0.33F},
       {0.12F, 0.105F, 0.085F},
       {0.88F, 0.84F, 0.68F},
       {0.72F, 0.73F, 0.70F},
       p.team_cloth,
       {0.48F, 0.30F, 0.15F}}};
  for (auto const& color : colors) {
    out[count++] = color;
  }
  if constexpr (Velites) {
    count += shield_fill_role_colors(p, parma_config(), out + count, max - count);
  }
  count += iberian_tunic_fill_role_colors(p, out + count, max - count);
  if constexpr (!Velites) {
    count += cloak_fill_role_colors(goatskin_config(), p, out + count, max - count);
  }
  return count;
}

auto make_spec(bool velites) -> Render::Creature::Pipeline::UnitVisualSpec {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  auto const& bind = Render::Humanoid::humanoid_bind_body_frames();
  QMatrix4x4 head = attachment_frame_transform(bind.head);

  head.scale(0.168F * (velites ? 1.0F : Render::Humanoid::k_slinger_head_scale));
  std::vector<StaticAttachmentSpec> attachments{
      gear_attachment(
          velites ? wolf_pelt() : slinger_headband(), HumanoidBone::Head, head),
      gear_attachment(hand_weapon(velites),
                      HumanoidBone::HandR,
                      attachment_frame_transform(bind.grip_r)),
  };
  if (velites) {
    attachments.push_back(gear_attachment(velites_field_gear(), HumanoidBone::Chest));
    attachments.push_back(iberian_tunic_make_static_attachment(k_tunic_roles));
    attachments.push_back(
        iberian_hem_band_make_static_attachment(true, k_tunic_roles + 1U));
    attachments.push_back(
        iberian_hem_band_make_static_attachment(false, k_tunic_roles + 1U));
    attachments.push_back(
        shield_make_static_attachment(parma_config(), k_shield_roles));
  } else {
    attachments.push_back(iberian_tunic_make_static_attachment(k_slinger_tunic_roles));
    attachments.push_back(
        cloak_make_static_attachment(goatskin_config(),
                                     shared_cloak_meshes(goatskin_config()),
                                     static_cast<std::uint16_t>(HumanoidBone::Chest),
                                     k_slinger_goatskin_roles));
    attachments.push_back(gear_attachment(slinger_bag_strap(), HumanoidBone::Chest));
    attachments.push_back(gear_attachment(slinger_waist_gear(),
                                          HumanoidBone::Pelvis,
                                          attachment_frame_transform(bind.waist)));
  }
  UnitVisualSpec spec;
  spec.debug_name = velites ? "troops/roman/velites" : "troops/carthage/slinger";
  spec.kind = CreatureKind::Humanoid;
  spec.creature_asset_id = k_humanoid_asset;
  spec.scaling =
      velites ? Humanoid::k_ranged_infantry_proportion_profile.as_pipeline_scaling()
              : ProportionScaling{0.94F, 1.05F, 0.90F};
  spec.archetype_id = ArchetypeRegistry::instance().register_unit_archetype(
      spec.debug_name,
      spec.kind,
      attachments,
      velites ? fill_gear_colors<true> : fill_gear_colors<false>,
      static_cast<std::uint8_t>(
          velites ? Render::Humanoid::HumanoidBodyVariant::Clean
                  : Render::Humanoid::HumanoidBodyVariant::BalearicSlinger));
  spec.animation_manifest.ranged_clip_override =
      velites ? Animation::k_humanoid_javelin_throw_clip
              : Animation::k_humanoid_sling_throw_clip;
  spec.animation_manifest.melee_clip_override = Animation::k_humanoid_archer_melee_clip;
  return spec;
}

class SkirmisherRenderer final : public HumanoidRendererBase {
public:
  explicit SkirmisherRenderer(bool velites)
      : HumanoidRendererBase(make_spec(velites))
      , m_velites(velites) {}
  void get_variant(const DrawContext& ctx,
                   std::uint32_t seed,
                   HumanoidVariant& v) const override {
    HumanoidRendererBase::get_variant(ctx, seed, v);
    float const variation = 0.89F + static_cast<float>(seed % 17U) * 0.013F;
    const QVector3D wool =
        m_velites ? QVector3D(0.86F, 0.82F, 0.72F) : QVector3D(0.50F, 0.45F, 0.37F);
    v.palette.cloth =
        Humanoid::blend_with_team(wool * variation, v.palette.cloth, 0.78F);
    v.palette.leather = {0.30F, 0.18F, 0.09F};
    v.palette.leather_dark = {0.20F, 0.13F, 0.08F};
    v.facial_hair.style = m_velites ? FacialHairStyle::None : FacialHairStyle::Stubble;
  }
  void adjust_variation(const DrawContext&,
                        std::uint32_t,
                        VariationParams& v) const override {
    v.bulk_scale *= m_velites ? 0.96F : 0.92F;
    v.stance_width *= m_velites ? 1.06F : 0.97F;
  }

private:
  bool m_velites;
};
} // namespace

void register_skirmisher_renderers(EntityRendererRegistry& registry) {
  // Construction registers a permanent archetype. Reuse these immutable
  // renderers when a new scene creates its own entity registry.
  static const auto slinger = std::make_shared<const SkirmisherRenderer>(false);
  static const auto velites = std::make_shared<const SkirmisherRenderer>(true);
  register_humanoid_renderer(registry, "troops/carthage/slinger", slinger);
  register_humanoid_renderer(registry, "troops/roman/velites", velites);
}
} // namespace Render::GL
