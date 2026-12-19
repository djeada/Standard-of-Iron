#include "render/entity/nations/roman/healer_renderer.h"

#include <QMatrix4x4>
#include <QString>
#include <QVector3D>
#include <qmatrix4x4.h>
#include <qstringliteral.h>
#include <qvectornd.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "animation/clip_manifest.h"
#include "animation/rig/humanoid_proportions.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/systems/nation_id.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/asset/bind_skeleton.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/humanoid_math.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/style_palette.h"
#include "render/creature/humanoid/schema/humanoid_proportion_profiles.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/entity/healer_renderer_common.h"
#include "render/entity/nations/equipment_loadout_catalog.h"
#include "render/entity/nations/roman/healer_style.h"
#include "render/entity/registry.h"
#include "render/equipment/armor/torso_local_archetype_utils.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/generated_equipment.h"
#include "render/equipment/helmets/headwear_mesh.h"
#include "render/equipment/helmets/helmet_alignment.h"
#include "render/equipment/humanoid_attachment_archetype.h"
#include "render/equipment/humanoid_equipment_archetype.h"
#include "render/equipment/renderer_constants.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/palette.h"
#include "render/frame/submitter.h"
#include "render/geom/garment_shell.h"
#include "render/geom/primitives.h"
#include "render/geom/transforms.h"
#include "render/math/math_utils.h"
#include "render/math/render_constants.h"

using Render::Geom::cylinder_between;
using Render::Geom::sphere_at;

namespace Render::GL::Roman {

namespace {

constexpr auto k_profile =
    Render::GL::Humanoid::k_support_proportion_profile.with_offset(
        {.x = -0.01F, .z = 0.02F});

constexpr std::uint32_t k_senator_role_count = 6;

constexpr auto k_senator_base_role =
    static_cast<std::uint8_t>(Render::Humanoid::k_humanoid_role_count + 1U);

enum SenatorPaletteSlot : std::uint8_t {
  k_toga_cloth_slot = 0U,
  k_toga_shade_slot = 1U,
  k_toga_clavus_slot = 2U,
  k_toga_gold_slot = 3U,
  k_toga_leather_slot = 4U,
  k_toga_laurel_slot = 5U,
};

auto senator_fill_role_colors(const HumanoidPalette& palette,
                              QVector3D* out,
                              std::size_t max) -> std::uint32_t {
  if (max < k_senator_role_count) {
    return 0U;
  }
  out[k_toga_cloth_slot] = QVector3D(0.95F, 0.92F, 0.85F);
  out[k_toga_shade_slot] = QVector3D(0.86F, 0.81F, 0.72F);
  // Rich Roman senatorial crimson-purpura harmonized with team tint.
  out[k_toga_clavus_slot] = Render::GL::Humanoid::saturate_color(
      QVector3D(0.58F, 0.085F, 0.115F) * 0.65F + palette.team_cloth * 0.35F);
  out[k_toga_gold_slot] = Render::GL::Humanoid::saturate_color(
      palette.metal * 0.45F + QVector3D(0.50F, 0.37F, 0.11F));
  out[k_toga_leather_slot] = palette.leather;
  out[k_toga_laurel_slot] = QVector3D(0.24F, 0.48F, 0.21F);
  return k_senator_role_count;
}

auto senator_extra_role_colors(const void* variant_void,
                               QVector3D* out,
                               std::uint32_t base_count,
                               std::size_t max_count) -> std::uint32_t {
  if (variant_void == nullptr || max_count <= base_count) {
    return base_count;
  }
  const auto& variant = *static_cast<const HumanoidVariant*>(variant_void);
  return base_count + senator_fill_role_colors(
                          variant.palette, out + base_count, max_count - base_count);
}

auto senator_toga_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    const auto& bind_frames = Render::Humanoid::humanoid_bind_body_frames();
    const AttachmentFrame& torso = bind_frames.torso;
    const AttachmentFrame& waist = bind_frames.waist;
    const TorsoLocalFrame torso_local = make_torso_local_frame(QMatrix4x4{}, torso);

    float const tr = torso.radius;

    float const y_top = 0.014F;
    float const y_waist = torso_local.point(waist.origin).y();
    float const y_hem = y_waist - 0.62F;

    float const waist_w = tr * 0.96F;
    float const waist_d = tr * 0.72F;
    float const rib_w = tr * 1.12F;
    float const rib_d = tr * 0.85F;
    float const bust_w = tr * 1.21F;
    float const bust_d = tr * 0.95F;
    float const chest_w = tr * 1.10F;
    float const chest_d = tr * 0.84F;

    float const y_rib = y_waist + ((y_top - y_waist) * 0.34F);
    float const y_bust = y_waist + ((y_top - y_waist) * 0.70F);
    float const skirt_mid_w = tr * 1.34F;
    float const skirt_mid_d = tr * 0.98F;
    float const hem_w = tr * 1.54F;
    float const hem_d = tr * 1.12F;

    RenderArchetypeBuilder builder{"roman_senator_toga"};

    struct TorsoSection {
      float width;
      float depth;
    };
    auto torso_at = [&](float y) -> TorsoSection {
      auto blend = [](float low, float high, float t) {
        return low + ((high - low) * t);
      };
      auto span = [](float from, float to, float y_value) {
        return std::clamp((y_value - from) / std::max(0.001F, to - from), 0.0F, 1.0F);
      };
      if (y <= y_rib) {
        float const t = span(y_waist, y_rib, y);
        return {blend(waist_w, rib_w, t), blend(waist_d, rib_d, t)};
      }
      if (y <= y_bust) {
        float const t = span(y_rib, y_bust, y);
        return {blend(rib_w, bust_w, t), blend(rib_d, bust_d, t)};
      }
      float const t = span(y_bust, y_top, y);
      return {blend(bust_w, chest_w, t), blend(bust_d, chest_d, t)};
    };

    auto add_band = [&](float y_center,
                        float thickness,
                        float half_w,
                        float half_d,
                        std::uint8_t slot) {
      QMatrix4x4 model;
      model.translate(0.0F, y_center, 0.0F);
      model.scale(half_w, thickness, half_d);
      builder.add_palette_mesh(get_unit_tapered_cylinder(1.0F, 1.0F, 24), model, slot);
    };

    // Full-length pleated Roman tunica & toga praetexta base shell.
    static const auto shell = make_garment_shell(
        {
            {y_hem, hem_w, hem_d, 0.0F, 0.016F},
            {y_hem + 0.085F, hem_w * 0.97F, hem_d * 0.97F, 0.0F, 0.018F},
            {y_waist - 0.30F, skirt_mid_w, skirt_mid_d, 0.0F, 0.020F},
            {y_waist, waist_w, waist_d},
            {y_rib, rib_w, rib_d},
            {y_bust, bust_w, bust_d},
            {y_top, chest_w, chest_d},
        },
        48,
        4,
        false,
        10);
    builder.add_palette_mesh(shell.get(), QMatrix4x4{}, k_toga_cloth_slot);

    // Refined praetexta hem border + thin gilded gold piping.
    add_band(
        y_hem + 0.020F, 0.036F, hem_w * 1.016F, hem_d * 1.016F, k_toga_clavus_slot);
    add_band(y_hem + 0.045F, 0.010F, hem_w * 1.008F, hem_d * 1.008F, k_toga_gold_slot);

    // Subtle neckline collar trim.
    add_band(
        y_top + 0.006F, 0.016F, chest_w * 0.62F, chest_d * 0.60F, k_toga_gold_slot);

    // Sleek vertical senatorial clavi stripes flush to the tunic chest.
    constexpr std::array<float, 4> k_clavus_fraction{{0.0F, 0.34F, 0.70F, 1.0F}};
    for (int side = -1; side <= 1; side += 2) {
      auto stripe_point = [&](float fraction) {
        float const y = y_waist + ((y_top - y_waist) * fraction) +
                        (fraction < 0.5F ? 0.025F : -0.018F);
        TorsoSection const section = torso_at(y);
        float const offset = 0.38F;
        float const x = static_cast<float>(side) * section.width * offset;
        float const z = section.depth * std::sqrt(1.0F - (offset * offset)) * 0.985F;
        return QVector3D(x, y, z);
      };
      for (std::size_t i = 1; i < k_clavus_fraction.size(); ++i) {
        builder.add_palette_mesh(
            get_unit_cylinder(10),
            cylinder_between(stripe_point(k_clavus_fraction[i - 1]),
                             stripe_point(k_clavus_fraction[i]),
                             0.011F),
            k_toga_clavus_slot);
      }
    }

    QVector3D const shoulder_l = torso_local.point(bind_frames.shoulder_l.origin);
    QVector3D const shoulder_r = torso_local.point(bind_frames.shoulder_r.origin);
    float const shoulder_x =
        std::abs(shoulder_l.x()) > 0.01F ? std::abs(shoulder_l.x()) : chest_w;

    // Smooth, tailored Roman tunic sleeves (no chunky stacked shoulder spheres).
    for (int side = -1; side <= 1; side += 2) {
      float const sx = static_cast<float>(side) * shoulder_x;
      QVector3D const sh_top(sx * 0.86F, y_top - 0.015F, 0.0F);
      QVector3D const sh_end(sx * 1.12F, y_top - 0.145F, 0.004F);
      builder.add_palette_mesh(get_unit_cylinder(14),
                               cylinder_between(sh_top, sh_end, 0.062F),
                               k_toga_cloth_slot);
      // Soft shoulder seam blend cap.
      builder.add_palette_mesh(
          get_unit_sphere(10, 14),
          local_scale_model(sh_top, QVector3D(0.064F, 0.056F, 0.062F)),
          k_toga_cloth_slot);
      // Subtle sleeve hem piping.
      builder.add_palette_mesh(
          get_unit_cylinder(14),
          cylinder_between(sh_end + QVector3D(0.0F, 0.016F, 0.0F), sh_end, 0.064F),
          k_toga_gold_slot);
    }

    // Sweeping ivory toga balteus & sinus drape across the torso with crimson edge
    // trim.
    float const drape_mid_y = y_top - 0.20F;
    TorsoSection const drape_mid_section = torso_at(drape_mid_y);
    TorsoSection const drape_low_section = torso_at(y_waist + 0.01F);
    QVector3D const drape_top(-shoulder_x * 0.74F, y_top + 0.028F, chest_d * 0.60F);
    QVector3D const drape_mid(
        -chest_w * 0.12F, drape_mid_y, drape_mid_section.depth * 1.06F);
    QVector3D const drape_low(
        waist_w * 0.94F, y_waist + 0.015F, drape_low_section.depth * 0.88F);

    auto build_front_drape = [&](float y_half_width, float z_lift, float y_shift) {
      constexpr unsigned int steps = 24;
      constexpr unsigned int columns = 5;
      std::vector<Vertex> vertices;
      std::vector<unsigned int> indices;
      for (unsigned int row = 0; row <= steps; ++row) {
        float const t = static_cast<float>(row) / steps;
        float const inv = 1.0F - t;
        QVector3D const center = drape_top * (inv * inv) +
                                 drape_mid * (2.0F * inv * t) + drape_low * (t * t);
        for (unsigned int col = 0; col < columns; ++col) {
          float const u = static_cast<float>(col) / (columns - 1);
          float const y = center.y() + y_shift + (u - 0.5F) * y_half_width;
          auto const section = torso_at(y);
          float const x = center.x();
          float const ratio = std::clamp(x / section.width, -0.98F, 0.98F);
          float const z = section.depth * std::sqrt(1.0F - ratio * ratio) + z_lift +
                          std::sin(u * std::numbers::pi_v<float>) * 0.024F;
          vertices.push_back({{x, y, z}, {0.0F, 0.0F, 1.0F}, {t, u}});
        }
      }
      for (unsigned int row = 0; row < steps; ++row) {
        for (unsigned int col = 0; col + 1 < columns; ++col) {
          unsigned int const a = row * columns + col;
          indices.insert(indices.end(),
                         {a, a + columns, a + 1, a + 1, a + columns, a + columns + 1});
        }
      }
      std::vector<QVector3D> normals(vertices.size());
      auto point = [&](unsigned int index) {
        auto const& p = vertices[index].position;
        return QVector3D(p[0], p[1], p[2]);
      };
      for (std::size_t i = 0; i < indices.size(); i += 3) {
        QVector3D const normal =
            QVector3D::crossProduct(point(indices[i + 1]) - point(indices[i]),
                                    point(indices[i + 2]) - point(indices[i]));
        for (std::size_t j = 0; j < 3; ++j) {
          normals[indices[i + j]] += normal;
        }
      }
      for (std::size_t i = 0; i < vertices.size(); ++i) {
        QVector3D const normal = normals[i].normalized();
        vertices[i].normal = {normal.x(), normal.y(), normal.z()};
      }
      return std::make_unique<Mesh>(vertices, indices);
    };
    static const auto drape = build_front_drape(0.175F, 0.018F, 0.0F);
    static const auto drape_border = build_front_drape(0.032F, 0.025F, -0.072F);
    builder.add_palette_mesh(drape.get(), QMatrix4x4{}, k_toga_shade_slot);
    builder.add_palette_mesh(drape_border.get(), QMatrix4x4{}, k_toga_clavus_slot);

    // Smooth curved toga panel draping over the left shoulder and down the back.
    static const auto back_drape = [&] {
      constexpr unsigned int steps = 18;
      constexpr unsigned int columns = 5;
      std::vector<Vertex> vertices;
      std::vector<unsigned int> indices;
      for (unsigned int row = 0; row <= steps; ++row) {
        float const t = static_cast<float>(row) / steps;
        float const y = (y_top + 0.026F) - t * 0.56F;
        auto const section = torso_at(std::max(y, y_waist));
        float const cx = -shoulder_x * (0.76F - 0.24F * t);
        float const half_w = 0.072F - 0.016F * t;
        for (unsigned int col = 0; col < columns; ++col) {
          float const u = static_cast<float>(col) / (columns - 1);
          float const x = cx + (u - 0.5F) * 2.0F * half_w;
          float const ratio =
              std::clamp(x / std::max(section.width, 0.05F), -0.96F, 0.96F);
          float const base_z = -(section.depth * std::sqrt(1.0F - ratio * ratio));
          float const skirt_flare = y < y_waist ? (y_waist - y) * 0.22F : 0.0F;
          float const z = base_z - 0.020F - skirt_flare -
                          std::sin(u * std::numbers::pi_v<float>) * 0.016F;
          vertices.push_back({{x, y, z}, {0.0F, 0.0F, -1.0F}, {t, u}});
        }
      }
      for (unsigned int row = 0; row < steps; ++row) {
        for (unsigned int col = 0; col + 1 < columns; ++col) {
          unsigned int const a = row * columns + col;
          indices.insert(indices.end(),
                         {a, a + 1, a + columns, a + 1, a + columns + 1, a + columns});
        }
      }
      std::vector<QVector3D> normals(vertices.size());
      auto point = [&](unsigned int index) {
        auto const& p = vertices[index].position;
        return QVector3D(p[0], p[1], p[2]);
      };
      for (std::size_t i = 0; i < indices.size(); i += 3) {
        QVector3D const normal =
            QVector3D::crossProduct(point(indices[i + 1]) - point(indices[i]),
                                    point(indices[i + 2]) - point(indices[i]));
        for (std::size_t j = 0; j < 3; ++j) {
          normals[indices[i + j]] += normal;
        }
      }
      for (std::size_t i = 0; i < vertices.size(); ++i) {
        QVector3D const normal = normals[i].normalized();
        vertices[i].normal = {normal.x(), normal.y(), normal.z()};
      }
      return std::make_unique<Mesh>(vertices, indices);
    }();
    builder.add_palette_mesh(back_drape.get(), QMatrix4x4{}, k_toga_shade_slot);

    // Shoulder fold bridge + ornate golden fibula clasp on the left shoulder.
    builder.add_palette_mesh(
        get_unit_sphere(10, 14),
        local_scale_model(QVector3D(-shoulder_x * 0.78F, y_top + 0.010F, 0.0F),
                          QVector3D(0.068F, 0.036F, chest_d * 0.96F)),
        k_toga_shade_slot);
    builder.add_palette_mesh(
        get_unit_sphere(8, 12),
        local_scale_model(
            QVector3D(-shoulder_x * 0.70F, y_top - 0.008F, chest_d * 0.72F),
            QVector3D(0.026F, 0.026F, 0.014F)),
        k_toga_gold_slot);

    // Senatorial waist cincture with central gilded medallion and hanging umbo fold.
    add_band(y_waist + 0.020F,
             0.036F,
             waist_w * 1.035F,
             waist_d * 1.035F,
             k_toga_clavus_slot);
    add_band(
        y_waist + 0.041F, 0.009F, waist_w * 1.032F, waist_d * 1.032F, k_toga_gold_slot);
    builder.add_palette_mesh(
        get_unit_sphere(8, 12),
        local_scale_model(QVector3D(0.0F, y_waist + 0.020F, waist_d * 1.04F),
                          QVector3D(0.030F, 0.024F, 0.016F)),
        k_toga_gold_slot);

    // Bronze-capped leather capsa (physician's scroll & herb case) at the right hip.
    QVector3D const capsa(waist_w * 1.02F, y_waist - 0.090F, waist_d * 0.16F);
    builder.add_palette_mesh(get_unit_cylinder(12),
                             cylinder_between(capsa + QVector3D(0.0F, 0.044F, 0.0F),
                                              capsa - QVector3D(0.0F, 0.044F, 0.0F),
                                              0.030F),
                             k_toga_leather_slot);
    builder.add_palette_mesh(get_unit_sphere(8, 12),
                             local_scale_model(capsa + QVector3D(0.0F, 0.046F, 0.0F),
                                               QVector3D(0.033F, 0.010F, 0.033F)),
                             k_toga_gold_slot);
    builder.add_palette_mesh(get_unit_sphere(8, 12),
                             local_scale_model(capsa - QVector3D(0.0F, 0.045F, 0.0F),
                                               QVector3D(0.032F, 0.009F, 0.032F)),
                             k_toga_gold_slot);
    builder.add_palette_mesh(
        get_unit_cylinder(8),
        cylinder_between(QVector3D(shoulder_r.x() * 0.42F, y_top - 0.025F, 0.0F),
                         capsa + QVector3D(0.0F, 0.038F, 0.0F),
                         0.008F),
        k_toga_leather_slot);

    return std::move(builder).build();
  }();
  return archetype;
}

auto senator_laurel_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    constexpr float pi = std::numbers::pi_v<float>;
    constexpr float k_head_r = 0.168F;

    RenderArchetypeBuilder builder{"roman_senator_laurel"};

    // Sculpted Roman "capite velato" priestly toga hood draping smoothly over the
    // crown, sides, and nape, framing the face in a dignified arched opening.
    auto build_hood_surface = [&](float radial_offset, bool flip_winding) {
      constexpr unsigned int k_rows = 14; // front brow arch (0) -> back/nape drape (1)
      constexpr unsigned int k_cols =
          24; // right side (0) -> crown (0.5) -> left side (1)
      std::vector<Vertex> vertices;
      std::vector<unsigned int> indices;
      vertices.reserve((k_rows + 1) * (k_cols + 1));

      for (unsigned int r = 0; r <= k_rows; ++r) {
        float const v = static_cast<float>(r) / static_cast<float>(k_rows);
        for (unsigned int c = 0; c <= k_cols; ++c) {
          float const u = static_cast<float>(c) / static_cast<float>(k_cols);
          // Arch angle around the face opening: -0.62*pi (right jaw) .. 0 (crown) ..
          // +0.62*pi (left jaw)
          float const theta = (u - 0.5F) * 1.28F * pi;
          float const side = std::sin(theta);
          float const up = std::cos(theta);

          // Front arch rim curves gently over the brow and down beside the cheeks.
          float const front_r = k_head_r * 1.13F + radial_offset;
          float const front_x = side * front_r * 1.02F;
          float const front_y = up >= 0.0F ? (0.045F + up * (front_r * 0.76F))
                                           : (0.045F + up * (front_r * 1.18F));
          float const front_z = 0.088F * std::max(0.0F, up) + 0.025F -
                                0.065F * (1.0F - std::max(0.0F, up));

          // Back/nape silhouette drapes smoothly over the skull and down into the toga
          // collar.
          float const back_r = k_head_r * 1.18F + radial_offset;
          float const back_x =
              side * back_r * (0.94F + 0.14F * (1.0F - std::max(0.0F, up)));
          float const back_y = -0.215F + 0.065F * std::max(0.0F, up);
          float const back_z = -(back_r * (0.92F + 0.12F * std::cos(theta * 0.5F)));

          // Smooth quadratic curve over the top/back of the skull so the hood hugs the
          // cranium.
          float const mid_r = k_head_r * 1.17F + radial_offset;
          float const mid_x = side * mid_r * 1.03F;
          float const mid_y = up >= 0.0F ? (0.065F + up * (mid_r * 0.88F))
                                         : (0.065F + up * (mid_r * 1.02F));
          float const mid_z = -0.045F - 0.055F * std::max(0.0F, up);

          float const inv = 1.0F - v;
          float const fold =
              std::sin(u * 4.0F * pi) * 0.006F * v * (1.0F - 0.4F * std::max(0.0F, up));
          QVector3D const p = QVector3D(front_x, front_y, front_z) * (inv * inv) +
                              QVector3D(mid_x, mid_y, mid_z) * (2.0F * inv * v) +
                              QVector3D(back_x, back_y, back_z) * (v * v) +
                              QVector3D(side * fold, 0.0F, -fold * 0.5F);

          vertices.push_back({{p.x(), p.y(), p.z()}, {0.0F, 1.0F, 0.0F}, {u, v}});
        }
      }

      const unsigned int stride = k_cols + 1;
      for (unsigned int r = 0; r < k_rows; ++r) {
        for (unsigned int c = 0; c < k_cols; ++c) {
          unsigned int const a = r * stride + c;
          unsigned int const b = a + 1;
          unsigned int const d = a + stride;
          unsigned int const e = d + 1;
          if (!flip_winding) {
            indices.insert(indices.end(), {a, d, b, b, d, e});
          } else {
            indices.insert(indices.end(), {a, b, d, b, e, d});
          }
        }
      }

      std::vector<QVector3D> normals(vertices.size());
      auto pt = [&](unsigned int idx) {
        auto const& p = vertices[idx].position;
        return QVector3D(p[0], p[1], p[2]);
      };
      for (std::size_t i = 0; i < indices.size(); i += 3) {
        QVector3D const n = QVector3D::crossProduct(
            pt(indices[i + 1]) - pt(indices[i]), pt(indices[i + 2]) - pt(indices[i]));
        for (std::size_t j = 0; j < 3; ++j) {
          normals[indices[i + j]] += n;
        }
      }
      for (std::size_t i = 0; i < vertices.size(); ++i) {
        QVector3D const n = normals[i].normalized();
        vertices[i].normal = {n.x(), n.y(), n.z()};
      }
      return std::make_unique<Mesh>(vertices, indices);
    };

    static const auto hood_outer = build_hood_surface(0.008F, false);
    static const auto hood_inner = build_hood_surface(-0.004F, true);
    builder.add_palette_mesh(hood_outer.get(), QMatrix4x4{}, k_toga_cloth_slot);
    builder.add_palette_mesh(hood_inner.get(), QMatrix4x4{}, k_toga_shade_slot);

    // Back crown closure cap so the hood is completely solid from behind and above.
    builder.add_palette_mesh(
        get_unit_sphere(12, 16),
        local_scale_model(
            QVector3D(0.0F, 0.042F, -0.022F),
            QVector3D(k_head_r * 1.10F, k_head_r * 1.04F, k_head_r * 1.08F)),
        k_toga_cloth_slot);

    // Crisp crimson-purpura praetexta border & gilded gold piping along the front hood
    // arch.
    constexpr int k_arch_segs = 20;
    auto arch_point = [&](int step, float r_boost, float z_boost) {
      float const u = static_cast<float>(step) / static_cast<float>(k_arch_segs);
      float const theta = (u - 0.5F) * 1.28F * pi;
      float const side = std::sin(theta);
      float const up = std::cos(theta);
      float const r = k_head_r * 1.13F + r_boost;
      float const x = side * r * 1.02F;
      float const y =
          up >= 0.0F ? (0.045F + up * (r * 0.76F)) : (0.045F + up * (r * 1.18F));
      float const z = 0.088F * std::max(0.0F, up) + 0.025F -
                      0.065F * (1.0F - std::max(0.0F, up)) + z_boost;
      return QVector3D(x, y, z);
    };
    for (int i = 0; i < k_arch_segs; ++i) {
      builder.add_palette_mesh(get_unit_cylinder(8),
                               cylinder_between(arch_point(i, 0.011F, 0.005F),
                                                arch_point(i + 1, 0.011F, 0.005F),
                                                0.014F),
                               k_toga_clavus_slot);
      builder.add_palette_mesh(get_unit_cylinder(8),
                               cylinder_between(arch_point(i, 0.004F, 0.012F),
                                                arch_point(i + 1, 0.004F, 0.012F),
                                                0.0065F),
                               k_toga_gold_slot);
    }

    // Subtle gilded brow clasp centered at the crest of the hood arch.
    builder.add_palette_mesh(
        get_unit_sphere(8, 10),
        local_scale_model(arch_point(k_arch_segs / 2, 0.014F, 0.014F),
                          QVector3D(0.022F, 0.016F, 0.010F)),
        k_toga_gold_slot);

    return std::move(builder).build();
  }();
  return archetype;
}

auto roman_asclepius_staff_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    constexpr float pi = std::numbers::pi_v<float>;
    constexpr std::uint8_t k_staff_wood_slot = 0U;
    constexpr std::uint8_t k_staff_gold_slot = 1U;
    constexpr std::uint8_t k_staff_laurel_slot = 2U;

    RenderArchetypeBuilder builder{"roman_asclepius_staff"};

    // Turned dark cypress healing staff shaft.
    QVector3D const foot(0.0F, -0.66F, 0.0F);
    QVector3D const crown(0.0F, 0.72F, 0.0F);
    builder.add_palette_mesh(get_unit_cylinder(12),
                             cylinder_between(foot, crown, 0.017F),
                             k_staff_wood_slot);

    // Gilded bronze foot ferrule and grip collar rings.
    builder.add_palette_mesh(
        get_unit_cylinder(12),
        cylinder_between(foot, foot + QVector3D(0.0F, 0.065F, 0.0F), 0.020F),
        k_staff_gold_slot);
    for (float y : {-0.14F, 0.12F, 0.64F}) {
      builder.add_palette_mesh(get_unit_sphere(8, 12),
                               local_scale_model(QVector3D(0.0F, y, 0.0F),
                                                 QVector3D(0.025F, 0.012F, 0.025F)),
                               k_staff_gold_slot);
    }

    // Coiled golden serpent of Asclepius winding up the upper staff.
    constexpr int k_coil_steps = 28;
    float const coil_y0 = 0.14F;
    float const coil_y1 = 0.66F;
    float const coil_turns = 2.6F;
    auto coil_point = [&](int idx) {
      float const t = static_cast<float>(idx) / static_cast<float>(k_coil_steps);
      float const angle = t * coil_turns * 2.0F * pi;
      float const r = 0.032F + 0.008F * std::sin(t * pi);
      return QVector3D(
          std::sin(angle) * r, coil_y0 + t * (coil_y1 - coil_y0), std::cos(angle) * r);
    };
    for (int i = 0; i < k_coil_steps; ++i) {
      float const t = (static_cast<float>(i) + 0.5F) / static_cast<float>(k_coil_steps);
      float const rad = 0.0055F + 0.0045F * std::sin(t * pi);
      builder.add_palette_mesh(get_unit_cylinder(8),
                               cylinder_between(coil_point(i), coil_point(i + 1), rad),
                               k_staff_gold_slot);
    }
    // Raised serpent head facing forward near the staff crown.
    QVector3D const head_pos =
        coil_point(k_coil_steps) + QVector3D(0.0F, 0.022F, 0.018F);
    builder.add_palette_mesh(
        get_unit_sphere(8, 10),
        local_scale_model(head_pos, QVector3D(0.014F, 0.012F, 0.022F)),
        k_staff_gold_slot);

    // Gilded laurel-wreath & solar finial crowning the Rod of Asclepius.
    constexpr int k_ring = 14;
    QVector3D const finial_center = crown + QVector3D(0.0F, 0.088F, 0.0F);
    for (int i = 0; i < k_ring; ++i) {
      auto ring_pt = [&](int step) {
        float const a =
            (static_cast<float>(step) / static_cast<float>(k_ring)) * 2.0F * pi;
        return finial_center +
               QVector3D(std::sin(a) * 0.068F, std::cos(a) * 0.072F, 0.0F);
      };
      builder.add_palette_mesh(get_unit_cylinder(8),
                               cylinder_between(ring_pt(i), ring_pt(i + 1), 0.008F),
                               (i % 2 == 0) ? k_staff_gold_slot : k_staff_laurel_slot);
    }
    builder.add_palette_mesh(
        get_unit_sphere(8, 12),
        local_scale_model(finial_center, QVector3D(0.024F, 0.024F, 0.016F)),
        k_staff_gold_slot);

    return std::move(builder).build();
  }();
  return archetype;
}

// The scholar carries a bound roll of papyrus instead of a healer's staff.
// Both props use the right grip so the baked mesh follows the hand in motion.
auto philosopher_scroll_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    RenderArchetypeBuilder builder{"philosopher_scroll"};
    builder.add_palette_cylinder({0, -0.22F, 0}, {0, 0.22F, 0}, 0.019F, 0U);
    builder.add_palette_cylinder({0, -0.18F, 0}, {0, 0.18F, 0}, 0.037F, 2U);
    for (float end : {-1.0F, 1.0F}) {
      builder.add_palette_cylinder(
          {0, end * 0.095F, 0}, {0, end * 0.113F, 0}, 0.040F, 0U);
      builder.add_palette_cylinder(
          {0, end * 0.18F, 0}, {0, end * 0.195F, 0}, 0.033F, 1U);
    }
    return std::move(builder).build();
  }();
  return archetype;
}

auto right_hand_attachment(const RenderArchetype& prop)
    -> Render::Creature::StaticAttachmentSpec {
  constexpr auto k_socket = Render::Humanoid::HumanoidSocket::GripR;
  constexpr auto k_bone = Render::Humanoid::HumanoidBone::HandR;
  QMatrix4x4 const bind_bone =
      Render::Humanoid::humanoid_bind_palette()[static_cast<std::size_t>(k_bone)];
  QMatrix4x4 const bind_socket = Render::Humanoid::bind_socket_transform(k_socket);
  auto spec = Render::Equipment::build_socket_static_attachment({
      .archetype = &prop,
      .socket_bone_index = static_cast<std::uint16_t>(k_bone),
      .bind_bone_transform = bind_bone,
      .bind_socket_transform = bind_socket,
      .mesh_from_socket = QMatrix4x4{},
  });
  spec.palette_role_remap[0] = Render::Humanoid::k_humanoid_wood_role;
  spec.palette_role_remap[1] =
      static_cast<std::uint8_t>(k_senator_base_role + k_toga_gold_slot);
  spec.palette_role_remap[2] =
      static_cast<std::uint8_t>(k_senator_base_role + k_toga_laurel_slot);
  return spec;
}

auto senator_toga_make_static_attachment(std::uint16_t chest_bone_index)
    -> Render::Creature::StaticAttachmentSpec {
  const auto& bind_frames = Render::Humanoid::humanoid_bind_body_frames();
  const TorsoLocalFrame torso_local =
      make_torso_local_frame(QMatrix4x4{}, bind_frames.torso);
  auto spec = Render::Equipment::build_static_attachment({
      .archetype = &senator_toga_archetype(),
      .socket_bone_index = chest_bone_index,
      .unit_local_pose_at_bind = torso_local.world,
  });
  for (std::uint8_t i = 0; i < static_cast<std::uint8_t>(k_senator_role_count); ++i) {
    spec.palette_role_remap[i] = static_cast<std::uint8_t>(k_senator_base_role + i);
  }
  return spec;
}

auto senator_laurel_make_static_attachment(std::uint16_t head_bone_index)
    -> Render::Creature::StaticAttachmentSpec {
  const auto& bind_frames = Render::Humanoid::humanoid_bind_body_frames();
  QMatrix4x4 const head_bind =
      make_humanoid_attachment_transform_scaled(QMatrix4x4{},
                                                bind_frames.head,
                                                QVector3D(0.0F, 0.0F, 0.0F),
                                                QVector3D(1.0F, 1.0F, 1.0F));
  auto spec = Render::Equipment::build_static_attachment({
      .archetype = &senator_laurel_archetype(),
      .socket_bone_index = head_bone_index,
      .unit_local_pose_at_bind = head_bind,
  });
  for (std::uint8_t i = 0; i < static_cast<std::uint8_t>(k_senator_role_count); ++i) {
    spec.palette_role_remap[i] = static_cast<std::uint8_t>(k_senator_base_role + i);
  }
  return spec;
}

auto philosopher_role_colors(const void* variant,
                             QVector3D* out,
                             std::uint32_t base_count,
                             std::size_t max_count) -> std::uint32_t {
  auto const count = senator_extra_role_colors(variant, out, base_count, max_count);
  if (count > base_count) {
    auto const& palette = static_cast<const HumanoidVariant*>(variant)->palette;
    auto* cloth = out + base_count;
    cloth[k_toga_cloth_slot] = palette.cloth;
    cloth[k_toga_shade_slot] = {0.91F, 0.85F, 0.69F};
    cloth[k_toga_clavus_slot] = palette.team_cloth;
    // The bare-headed philosopher can use the laurel slot for papyrus.
    cloth[k_toga_laurel_slot] = {0.98F, 0.88F, 0.64F};
  }
  return count;
}

enum class RobeLoadout {
  Healer,
  UnarmedHealer,
  Philosopher
};

auto register_robed_archetype(std::string_view debug_name,
                              RobeLoadout loadout) -> Render::Creature::ArchetypeId {
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  const auto* base_desc =
      registry.get(Render::Creature::ArchetypeRegistry::k_humanoid_base);
  if (base_desc == nullptr) {
    return Render::Creature::k_invalid_archetype;
  }

  Render::Creature::ArchetypeDescriptor desc = *base_desc;
  desc.debug_name = std::string(debug_name);
  desc.bake_attachments[desc.bake_attachment_count++] =
      senator_toga_make_static_attachment(
          static_cast<std::uint16_t>(Render::Humanoid::HumanoidBone::Chest));
  if (loadout == RobeLoadout::Philosopher) {
    desc.bake_attachments[desc.bake_attachment_count++] =
        right_hand_attachment(philosopher_scroll_archetype());
    desc.append_extra_role_colors_fn(&philosopher_role_colors);
  } else {
    desc.bake_attachments[desc.bake_attachment_count++] =
        senator_laurel_make_static_attachment(
            static_cast<std::uint16_t>(Render::Humanoid::HumanoidBone::Head));
    if (loadout == RobeLoadout::Healer) {
      desc.bake_attachments[desc.bake_attachment_count++] =
          right_hand_attachment(roman_asclepius_staff_archetype());
    }
    desc.append_extra_role_colors_fn(&senator_extra_role_colors);
  }
  desc.role_count =
      static_cast<std::uint8_t>(k_senator_base_role + k_senator_role_count);
  return registry.register_archetype(desc);
}

class PhilosopherRenderer final : public HumanoidRendererBase {
public:
  PhilosopherRenderer(std::string_view key, QVector3D cloth)
      : m_cloth(cloth) {
    static const auto archetype =
        register_robed_archetype("philosopher", RobeLoadout::Philosopher);
    Render::Creature::Pipeline::UnitVisualSpec spec{};
    spec.debug_name = key;
    spec.scaling = k_profile.as_pipeline_scaling();
    spec.archetype_id = archetype;
    set_visual_spec(spec);
  }

  void get_variant(const DrawContext& ctx,
                   std::uint32_t seed,
                   HumanoidVariant& variant) const override {
    HumanoidRendererBase::get_variant(ctx, seed, variant);
    variant.palette.cloth = m_cloth;
    variant.facial_hair.style = FacialHairStyle::LongBeard;
    variant.facial_hair.greyness = 0.90F;
  }

private:
  QVector3D m_cloth;
};

auto roman_senator_archetype() -> Render::Creature::ArchetypeId {
  static const auto archetype =
      register_robed_archetype("troops/roman/healer", RobeLoadout::Healer);
  return archetype;
}

auto roman_senator_unarmed_archetype() -> Render::Creature::ArchetypeId {
  static const auto archetype = register_robed_archetype("troops/roman/healer/unarmed",
                                                         RobeLoadout::UnarmedHealer);
  return archetype;
}

auto roman_healer_variant_table() -> const Animation::ArchetypeVariantTable& {
  static const Animation::ArchetypeVariantTable table = [] {
    Animation::ArchetypeVariantTable value;
    value.archetype_for_pose[static_cast<std::size_t>(
        Animation::PoseIntent::AttackMelee)] = roman_senator_unarmed_archetype();
    return value;
  }();
  return table;
}

void decorate_roman_healer_variant(const DrawContext&,
                                   std::uint32_t seed,
                                   const Render::GL::HealerStyleConfig&,
                                   HumanoidVariant& v) {
  float const hair_roll = hash_01(seed ^ 0xA5C1E0U);
  v.facial_hair.style = FacialHairStyle::ShortBeard;
  v.facial_hair.length = 0.65F;
  v.facial_hair.thickness = 0.80F;
  v.facial_hair.coverage = 0.78F;
  if (hair_roll < 0.45F) {
    v.facial_hair.color = QVector3D(0.18F, 0.14F, 0.11F);
    v.facial_hair.greyness = 0.35F;
  } else if (hair_roll < 0.80F) {
    v.facial_hair.color = QVector3D(0.28F, 0.25F, 0.22F);
    v.facial_hair.greyness = 0.58F;
  } else {
    v.facial_hair.color = QVector3D(0.15F, 0.11F, 0.09F);
    v.facial_hair.greyness = 0.18F;
  }
}

const Render::Creature::Pipeline::UnitVisualSpec&
roman_healer_visual_spec(std::string_view,
                         std::string_view,
                         Render::Creature::Pipeline::CreatureAssetId,
                         const Render::GL::HealerStyleConfig& style,
                         const Render::GL::Humanoid::ProportionProfile& profile) {
  using namespace Render::Creature::Pipeline;

  static const UnitVisualSpec spec = [&]() {
    const auto loadout =
        Render::GL::Nation::resolve_equipment_loadout("troops/roman/healer");
    const std::array<EquipmentHandle, 2> handles{
        style.show_helmet ? loadout.helmet_handle : k_invalid_equipment_handle,
        style.show_armor ? loadout.armor_handle : k_invalid_equipment_handle};

    UnitVisualSpec out{};
    out.kind = CreatureKind::Humanoid;
    out.debug_name = "troops/roman/healer";
    out.scaling = profile.as_pipeline_scaling();
    out.archetype_id = resolve_humanoid_equipment_archetype(
        "troops/roman/healer", roman_senator_archetype(), handles);
    out.creature_asset_id = Render::Creature::Pipeline::k_stave_caster_humanoid_asset;
    out.animation_manifest.variant_table = &roman_healer_variant_table();
    out.animation_manifest.melee_clip_for_variant =
        &Animation::humanoid_unarmed_melee_clip;
    return out;
  }();
  return spec;
}

const HealerRendererProfile k_healer_profile{
    .proportion_profile = k_profile,
    .visual_spec_factory = &roman_healer_visual_spec,
    .variant_decorator = &decorate_roman_healer_variant,
    .ensure_styles_registered = &register_roman_healer_style,
};

const std::array<HealerRendererRegistration, 1> k_healer_renderers{{
    {"troops/roman/healer",
     "roman_republic",
     Render::Creature::Pipeline::k_stave_caster_humanoid_asset},
}};

} // namespace

void register_healer_renderer(Render::GL::EntityRendererRegistry& registry) {
  register_healer_renderer_profile(registry, k_healer_profile, k_healer_renderers);
}

void register_philosopher_renderers(EntityRendererRegistry& registry) {
  auto const add = [&](const char* key, QVector3D cloth) {
    register_humanoid_renderer(
        registry, key, std::make_shared<PhilosopherRenderer>(key, cloth));
  };
  add("troops/roman/philosopher", {0.20F, 0.28F, 0.46F});
  add("troops/carthage/philosopher", {0.16F, 0.36F, 0.35F});
}

} // namespace Render::GL::Roman
