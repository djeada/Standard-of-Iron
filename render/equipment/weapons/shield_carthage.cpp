#include "render/equipment/weapons/shield_carthage.h"

#include <array>
#include <cmath>
#include <deque>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "render/creature/humanoid/asset/bind_skeleton.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/equipment_archetype_helpers.h"
#include "render/equipment/equipment_cache_key.h"
#include "render/equipment/equipment_submit.h"
#include "render/equipment/material_palette.h"
#include "render/equipment/weapons/shield_anchor.h"
#include "render/equipment/weapons/shield_inlay.h"
#include "render/frame/render_archetype.h"
#include "render/geom/mesh.h"
#include "render/geom/primitives.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {

namespace {

enum CarthageShieldPaletteSlot : std::uint8_t {
  k_shield_slot = 0U,
  k_trim_slot = 1U,
  k_ivory_slot = 2U,
  k_grip_slot = 3U,
};

auto create_unit_hemisphere_mesh(int lat_segments = 12,
                                 int lon_segments = 32) -> std::unique_ptr<Mesh> {
  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;
  vertices.reserve((lat_segments + 1) * (lon_segments + 1));

  for (int lat = 0; lat <= lat_segments; ++lat) {
    float const v = static_cast<float>(lat) / static_cast<float>(lat_segments);
    float const phi = v * (std::numbers::pi_v<float> * 0.5F);
    float const z = std::cos(phi);
    float const ring_r = std::sin(phi);

    for (int lon = 0; lon <= lon_segments; ++lon) {
      float const u = static_cast<float>(lon) / static_cast<float>(lon_segments);
      float const theta = u * 2.0F * std::numbers::pi_v<float>;
      float const x = ring_r * std::cos(theta);
      float const y = ring_r * std::sin(theta);

      QVector3D normal(x, y, z);
      normal.normalize();
      vertices.push_back({{x, y, z}, {normal.x(), normal.y(), normal.z()}, {u, v}});
    }
  }

  int const row = lon_segments + 1;
  for (int lat = 0; lat < lat_segments; ++lat) {
    for (int lon = 0; lon < lon_segments; ++lon) {
      int const a = lat * row + lon;
      int const b = a + 1;
      int const c = (lat + 1) * row + lon + 1;
      int const d = (lat + 1) * row + lon;

      indices.push_back(a);
      indices.push_back(d);
      indices.push_back(c);
      indices.push_back(c);
      indices.push_back(b);
      indices.push_back(a);
    }
  }

  return std::make_unique<Mesh>(vertices, indices);
}

// The hollow of the dish, facing the man who carries it.
auto create_dish_lining_mesh() -> std::unique_ptr<Mesh> {
  constexpr int k_rings = 4;
  constexpr int k_segments = 20;
  constexpr int k_row = k_segments + 1;
  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;
  for (int ring = 0; ring <= k_rings; ++ring) {
    float const v = static_cast<float>(ring) / static_cast<float>(k_rings);
    float const phi = v * std::numbers::pi_v<float> * 0.5F;
    for (int segment = 0; segment <= k_segments; ++segment) {
      float const u = static_cast<float>(segment) / static_cast<float>(k_segments);
      float const theta = u * 2.0F * std::numbers::pi_v<float>;
      QVector3D const point(std::sin(phi) * std::cos(theta),
                            std::sin(phi) * std::sin(theta),
                            std::cos(phi));
      vertices.push_back({{point.x(), point.y(), point.z()},
                          {-point.x(), -point.y(), -point.z()},
                          {u, v}});
    }
  }
  for (int ring = 0; ring < k_rings; ++ring) {
    for (int segment = 0; segment < k_segments; ++segment) {
      auto const a = static_cast<unsigned int>(ring * k_row + segment);
      auto const b = a + 1U;
      auto const c = a + k_row + 1U;
      auto const d = a + k_row;
      indices.insert(indices.end(), {a, c, d, c, a, b});
    }
  }
  return std::make_unique<Mesh>(vertices, indices);
}

} // namespace

auto shield_dome_mesh() -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("equipment/carthage_shield/hemisphere"),
      [] { return create_unit_hemisphere_mesh(); });
}

namespace {

constexpr QVector3D k_grip_centre{0.0F, 0.0F, -0.030F};
constexpr float k_base_shield_diameter = 1.105F;
constexpr float k_sun_height = 0.055F;

// Coordinates on the unit dome. The same transform fits a foot or cavalry shield.
auto dome_point(float x, float y) -> QVector3D {
  return {x, y, std::sqrt(std::max(0.0F, 1.0F - x * x - y * y)) + 0.018F};
}

void add_ring(ShieldInlay& inlay, float inner, float outer) {
  inlay.strip(48, [=](float t) {
    float const angle = 2.0F * std::numbers::pi_v<float> * t;
    QVector2D const ray(std::cos(angle), std::sin(angle));
    return ShieldInlay::Edge{inner * ray, outer * ray};
  });
}

auto bronze_rim() -> std::unique_ptr<Mesh> {
  ShieldInlay rim(dome_point);
  add_ring(rim, 0.766F, 0.811F);
  add_ring(rim, 0.905F, 0.952F);
  add_ring(rim, 0.952F, 0.978F);
  add_ring(rim, 0.978F, 0.991F);
  // Eight studs on the rim and four longer ones radiating from the sun.
  auto stud = [&](QVector2D centre, float angle, float start, float length) {
    QVector2D const ray(std::cos(angle), std::sin(angle));
    QVector2D const tangent(-ray.y(), ray.x());
    rim.strip(2, [&](float t) {
      QVector2D const c = centre + (start + length * t) * ray;
      QVector2D const width = (0.052F * (1.0F - std::abs(2.0F * t - 1.0F))) * tangent;
      return ShieldInlay::Edge{c - width, c + width};
    });
  };
  constexpr float k_pi = std::numbers::pi_v<float>;
  for (int i = 0; i < 8; ++i) {
    stud({}, k_pi * static_cast<float>(i) / 4.0F, 0.826F, 0.064F);
  }
  for (int i = 1; i <= 4; ++i) {
    stud({0.0F, k_sun_height}, k_pi * static_cast<float>(i) / 5.0F, 0.276F, 0.21F);
  }
  return rim.mesh();
}

auto ivory_crescent() -> std::unique_ptr<Mesh> {
  ShieldInlay crescent(dome_point);
  crescent.strip(32, [](float t) {
    float const angle = (2.0F * t - 1.0F) * std::numbers::pi_v<float> * 0.5F;
    float const x = 0.625F * std::sin(angle);
    float const arc = std::cos(angle);
    return ShieldInlay::Edge{QVector2D(x, 0.30F - 0.89F * arc),
                             QVector2D(x, 0.30F - 0.60F * arc)};
  });
  crescent.strip(2, [](float t) {
    float const half_width = 0.096F * (1.0F - std::abs(2.0F * t - 1.0F));
    return ShieldInlay::Edge{QVector2D(-half_width, 0.38F + t * 0.27F),
                             QVector2D(half_width, 0.38F + t * 0.27F)};
  });
  return crescent.mesh();
}

auto carthage_shield_archetype(float scale_multiplier) -> const RenderArchetype& {
  struct CachedArchetype {
    int scale_key{0};
    RenderArchetype archetype;
  };

  static std::deque<CachedArchetype> cache;
  int const scale_key = equipment_key(scale_multiplier);
  for (const auto& entry : cache) {
    if (entry.scale_key == scale_key) {
      return entry.archetype;
    }
  }

  float const shield_radius = (k_base_shield_diameter * 0.5F) * scale_multiplier;
  float const dome_depth = shield_radius * 0.48F;
  RenderArchetypeBuilder builder{"carthage_shield_" + std::to_string(scale_key)};

  QMatrix4x4 dome;
  dome.scale(shield_radius, shield_radius, dome_depth);
  builder.add_palette_mesh(shield_dome_mesh(), dome, k_shield_slot, nullptr, 1.0F, 4);

  auto& cache_geometry = SharedGeometryCache::instance();
  constexpr float k_board_thickness = 0.035F;
  QMatrix4x4 lining = dome;
  lining.scale(1.0F - k_board_thickness);
  builder.add_palette_mesh(
      cache_geometry.get_or_build(geometry_key("equipment/carthage_shield/lining"),
                                  create_dish_lining_mesh),
      lining,
      k_grip_slot,
      nullptr,
      1.0F,
      4);
  builder.add_palette_mesh(
      cache_geometry.get_or_build(geometry_key("equipment/carthage_shield/rim"),
                                  bronze_rim),
      dome,
      k_trim_slot,
      nullptr,
      1.0F,
      4);
  builder.add_palette_mesh(
      cache_geometry.get_or_build(geometry_key("equipment/carthage_shield/crescent"),
                                  ivory_crescent),
      dome,
      k_ivory_slot,
      nullptr,
      1.0F,
      4);

  QMatrix4x4 sun;
  sun.translate(0.0F, shield_radius * k_sun_height, dome_depth * 0.962F);
  sun.scale(shield_radius * 0.228F, shield_radius * 0.228F, shield_radius * 0.116F);
  builder.add_palette_mesh(shield_dome_mesh(), sun, k_trim_slot, nullptr, 1.0F, 4);
  // Seat the mounts on a latitude of the dish. Its curvature and depth
  // change with shield size, while the bar in the hand stays the same size.
  QMatrix4x4 grip;
  grip.translate(k_grip_centre);
  builder.add_palette_mesh(
      cache_geometry.get_or_build(
          geometry_key("equipment/carthage_shield/grip", scale_key),
          [=] {
            constexpr float angle = std::numbers::pi_v<float> / 8.0F;
            return create_shield_grip(shield_radius * std::sin(angle),
                                      dome_depth * std::cos(angle) - k_grip_centre.z(),
                                      0.48F * std::tan(angle));
          }),
      grip,
      k_grip_slot,
      nullptr,
      1.0F,
      4);

  cache.push_back({scale_key, std::move(builder).build()});
  return cache.back().archetype;
}

auto shield_basis_transform(const QMatrix4x4& parent,
                            const AttachmentFrame& shield_frame) -> QMatrix4x4 {
  return parent * attachment_frame_transform(shield_frame);
}

auto carthage_shield_local_pose() -> QMatrix4x4 {
  return shield_pose_at_grip(k_grip_centre,
                             Animation::ShieldFormationPose::CarthageFront);
}

} // namespace

CarthageShieldRenderer::CarthageShieldRenderer(float scale_multiplier)
    : ShieldRenderer([]() {
      ShieldRenderConfig config;
      config.shield_color = Nation::k_carthage_materials.cloth;
      config.trim_color = Nation::k_carthage_materials.accent;
      config.metal_color = Nation::k_carthage_materials.metal;
      config.shield_radius = k_base_shield_diameter * 0.5F;
      config.shield_aspect = 1.0F;
      return config;
    }())
    , m_scale_multiplier(scale_multiplier) {
}

void CarthageShieldRenderer::render(const DrawContext& ctx,
                                    const BodyFrames& frames,
                                    const HumanoidPalette& palette,
                                    const HumanoidAnimationContext& anim,
                                    EquipmentBatch& batch) {
  submit({m_scale_multiplier}, ctx, frames, palette, anim, batch);
}

void CarthageShieldRenderer::submit(const CarthageShieldConfig& config,
                                    const DrawContext& ctx,
                                    const BodyFrames& frames,
                                    const HumanoidPalette& palette,
                                    const HumanoidAnimationContext&,
                                    EquipmentBatch& batch) {
  AttachmentFrame const shield_frame = resolve_left_shield_frame(frames);
  QMatrix4x4 pose_adjustment;
  if (frames.shield_l.radius > 0.0F) {
    pose_adjustment = bind_left_shield_pose_calibration();
  }
  std::array<QVector3D, k_carthage_shield_role_count> palette_slots;
  (void)carthage_shield_fill_role_colors(
      palette, palette_slots.data(), palette_slots.size());
  append_equipment_archetype(batch,
                             carthage_shield_archetype(config.scale_multiplier),
                             shield_basis_transform(ctx.model, shield_frame) *
                                 pose_adjustment * carthage_shield_local_pose(),
                             palette_slots);
}

auto carthage_shield_fill_role_colors(const HumanoidPalette& palette,
                                      QVector3D* out,
                                      std::size_t max) -> std::uint32_t {
  if (max < k_carthage_shield_role_count) {
    return 0;
  }
  out[k_shield_slot] =
      palette.team_cloth * 0.66F + Nation::k_carthage_materials.cloth * 0.15F;
  out[k_trim_slot] = Nation::k_carthage_materials.accent;
  out[k_ivory_slot] = Nation::k_punic_ivory;
  out[k_grip_slot] = palette.leather;
  return k_carthage_shield_role_count;
}

auto carthage_shield_make_static_attachment(const CarthageShieldConfig& config,
                                            std::uint8_t base_role_byte)
    -> Render::Creature::StaticAttachmentSpec {
  constexpr auto k_bone = Render::Humanoid::HumanoidBone::HandL;
  QMatrix4x4 const bind_bone =
      Render::Humanoid::humanoid_bind_palette()[static_cast<std::size_t>(k_bone)];
  auto const& bind_shield = Render::Humanoid::humanoid_bind_body_frames().shield_l;
  QMatrix4x4 const bind_socket = attachment_frame_transform(bind_shield);
  auto spec = Render::Equipment::build_socket_static_attachment({
      .archetype = &carthage_shield_archetype(config.scale_multiplier),
      .socket_bone_index = static_cast<std::uint16_t>(k_bone),
      .bind_bone_transform = bind_bone,
      .bind_socket_transform = bind_socket,
      .mesh_from_socket =
          bind_left_shield_pose_calibration() * carthage_shield_local_pose(),
  });
  spec.grip = Render::Creature::AttachmentGrip::Crossbar;
  spec.palette_role_remap[k_shield_slot] = base_role_byte;
  spec.palette_role_remap[k_trim_slot] = static_cast<std::uint8_t>(base_role_byte + 1U);
  spec.palette_role_remap[k_ivory_slot] =
      static_cast<std::uint8_t>(base_role_byte + 2U);
  spec.palette_role_remap[k_grip_slot] = static_cast<std::uint8_t>(base_role_byte + 3U);
  polish_metal_slots(spec, {k_trim_slot});
  return spec;
}

} // namespace Render::GL
