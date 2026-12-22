#include "render/creature/humanoid/asset/humanoid_beard_mesh.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

#include "render/creature/humanoid/asset/humanoid_face_mesh.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/geom/mesh.h"
#include "render/geom/sheet_mesh.h"

namespace Render::Humanoid {

namespace {

using Render::GL::Vertex;
constexpr float k_pi = std::numbers::pi_v<float>;
constexpr std::uint8_t k_head_bone = static_cast<std::uint8_t>(HumanoidBone::Head);
constexpr std::uint8_t k_chest_bone = static_cast<std::uint8_t>(HumanoidBone::Chest);

auto smooth(float t) -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

// A continuous sheet turns under the chin and back into the jaw. Keeping
// the locks on that surface closes the gaps between individual tufts.
struct BeardMesh {
  std::vector<Vertex> vertices;
  std::vector<unsigned> indices;

  void append(const GL::SheetGrid& grid) {
    auto const normals = GL::sheet_grid_normals(grid, true);
    auto const start = static_cast<unsigned>(vertices.size());
    for (int row = 0; row < grid.rows; ++row) {
      for (int col = 0; col < grid.columns; ++col) {
        auto const index = grid.index(col, row);
        auto const& point = grid.positions[index];
        auto const p = point / k_beard_head_silhouette_radius;
        auto const& n = normals[index];
        auto const& uv = grid.uvs[index];
        Vertex v{{p.x(), p.y(), p.z()}, {n.x(), n.y(), n.z()}, {uv.x(), uv.y()}};
        v.color_role = k_humanoid_hair_role;
        // Longer tips stay close to the chest as the head turns.
        float const w = 0.80F * smooth((-point.y() - 0.145F) / 0.095F);
        v.bone_indices = {k_head_bone, k_chest_bone, 0, 0};
        v.bone_weights = {1.0F - w, w, 0.0F, 0.0F};
        vertices.push_back(v);
        if (row && col) {
          auto const d = start + static_cast<unsigned>(index);
          auto const b = d - static_cast<unsigned>(grid.columns);
          indices.insert(indices.end(), {b - 1, d - 1, b, b, d - 1, d});
        }
      }
    }
  }
};

auto beard(HumanoidBodyVariant variant, bool detailed) -> GL::SheetGrid {
  bool const goatee = variant == HumanoidBodyVariant::LongGoatee;
  bool const full = variant == HumanoidBodyVariant::FullBeard;
  bool const short_cut = variant == HumanoidBodyVariant::ShortBeard;
  float const length = short_cut ? 0.022F : full ? 0.118F : goatee ? 0.094F : 0.048F;
  float const forward = short_cut ? -0.024F : full ? 0.039F : 0.013F;
  float const span = goatee ? 0.41F : 1.425F;

  GL::SheetGrid grid;
  grid.columns = detailed ? (goatee ? 25 : 73) : (goatee ? 7 : 15);
  grid.rows = detailed ? 21 : 8;
  for (int row = 0; row < grid.rows; ++row) {
    float const t = static_cast<float>(row) / (grid.rows - 1);
    for (int col = 0; col < grid.columns; ++col) {
      float const u = 2.0F * col / (grid.columns - 1) - 1.0F;
      float const a = span * u;
      float const side = std::abs(u);
      float const edge = 1.0F - smooth((side - 0.85F) / 0.15F);
      float const jaw = 1.0F - side * side;
      float const wave = (goatee ? 5.0F : 15.0F) * k_pi * u +
                         0.78F * std::sin(12.0F * u + 5.0F * t) +
                         0.4F * std::cos(u * 5.0F - 10.0F * t);
      float const lock = detailed ? 0.5F + 0.5F * std::cos(wave) : 0.5F;
      float const volume =
          (short_cut ? 0.008F : 0.013F) * (0.78F + 0.38F * lock) * edge;
      // Leave space for the mouth before sweeping up into the sideburns.
      float const root = -0.115F +
                         (goatee ? 0.0F
                                 : 0.018F * smooth((side - 0.19F) / 0.22F) +
                                       0.039F * smooth((side - 0.26F) / 0.67F) +
                                       0.041F * smooth((side - 0.75F) / 0.18F)) -
                         0.002F * lock;
      float const turn = goatee ? -0.132F : -0.131F + 0.048F * side * side;
      QVector3D const direction(std::sin(a), 0.0F, std::cos(a));
      QVector3D p;
      if (t <= 0.4F) {
        float const y = std::lerp(root, turn, t / 0.4F);
        p = humanoid_head_point(y, a);
        p += direction * std::lerp(-0.002F, volume + 0.0015F * edge, smooth(t / 0.16F));
      } else {
        auto const start =
            humanoid_head_point(turn, a) + direction * (volume + 0.0015F * edge);
        float const hang = jaw * ((1.0F + 0.22F * side) * length +
                                  (short_cut ? 0.003F : 0.006F) * lock);
        QVector3D const tip(start.x() * (1.0F - (short_cut ? 0.16F
                                                 : goatee  ? 0.32F
                                                           : 0.15F) *
                                                    jaw),
                            turn - hang,
                            start.z() + forward * jaw);
        if (t < 0.80F) {
          float const v = (t - 0.4F) / 0.4F;
          float const curl = std::sin(k_pi * v) * jaw;
          p = start * (1.0F - v) + tip * v +
              direction * ((short_cut ? 0.004F : 0.008F) * curl);
          p.setY(p.y() - 0.007F * curl);
        } else {
          float const v = (t - 0.8F) / 0.2F;
          auto const under = humanoid_head_point(turn + 0.003F, a) * 0.90F;
          p = tip * (1.0F - v) + under * v -
              direction * (0.011F * std::sin(k_pi * v) * jaw);
          p.setY(std::lerp(tip.y(), under.y(), v * v));
        }
      }
      // Lay long locks over the breastplate when the wearer nods.
      float const chest = smooth((-p.y() - 0.143F) / 0.090F);
      p.setZ(p.z() + chest * 0.034F);
      grid.positions.push_back(p);
      grid.uvs.emplace_back(0.61F + 0.49F * lock, 4.0F + wave + 16.0F * k_pi);
    }
  }
  return grid;
}

auto moustache(bool long_tips, bool detailed) -> GL::SheetGrid {
  GL::SheetGrid grid;
  grid.columns = detailed ? 41 : 15;
  grid.rows = detailed ? 9 : 4;
  for (int row = 0; row < grid.rows; ++row) {
    float const v = 2.0F * row / (grid.rows - 1) - 1.0F;
    for (int col = 0; col < grid.columns; ++col) {
      float const u = 2.0F * col / (grid.columns - 1) - 1.0F;
      float const across = std::abs(u);
      float const centre = smooth(across / 0.21F);
      float const corner = smooth((across - 0.39F) / 0.57F);
      float const width = (long_tips ? 0.010F : 0.008F) * (0.48F + 0.52F * centre) *
                          (1.0F - 0.91F * corner);
      float const x = u * (long_tips ? 0.059F : 0.049F);
      float const y = -0.091F + 0.0035F * centre - 0.020F * corner - v * width;
      auto const [skin, n] = humanoid_face_point({x, y});
      float const curl = std::cos(10.0F * k_pi * v * 0.25F + 7.0F * across);
      float const relief =
          (1.0F - v * v) * (0.007F + width * 0.55F + 0.001F * curl) * (1.0F - corner);
      grid.positions.push_back(skin + n * (relief - 0.0007F));
      grid.uvs.emplace_back(0.82F + 0.17F * curl, 9.0F + 4.0F * v + across);
    }
  }
  return grid;
}

} // namespace

auto body_variant_for_facial_hair(Render::GL::FacialHairStyle style) noexcept
    -> HumanoidBodyVariant {
  using Render::GL::FacialHairStyle;
  switch (style) {
  case FacialHairStyle::ShortBeard:
    return HumanoidBodyVariant::ShortBeard;
  case FacialHairStyle::FullBeard:
  case FacialHairStyle::LongBeard:
    return HumanoidBodyVariant::FullBeard;
  case FacialHairStyle::Goatee:
    return HumanoidBodyVariant::LongGoatee;
  case FacialHairStyle::MustacheAndBeard:
    return HumanoidBodyVariant::MustacheBeard;
  case FacialHairStyle::None:
  case FacialHairStyle::Stubble:
  case FacialHairStyle::Mustache:
    break;
  }
  return HumanoidBodyVariant::Clean;
}

auto body_variant_name_suffix(HumanoidBodyVariant variant) noexcept
    -> std::string_view {
  switch (variant) {
  case HumanoidBodyVariant::ShortBeard:
    return "_short_beard";
  case HumanoidBodyVariant::FullBeard:
    return "_full_beard";
  case HumanoidBodyVariant::LongGoatee:
    return "_long_goatee";
  case HumanoidBodyVariant::MustacheBeard:
    return "_mustache_beard";
  case HumanoidBodyVariant::BalearicSlinger:
    return "_balearic_slinger";
  case HumanoidBodyVariant::Woman:
    return "_woman";
  case HumanoidBodyVariant::Clean:
  case HumanoidBodyVariant::Count:
    break;
  }
  return "";
}

auto build_humanoid_beard_mesh(HumanoidBodyVariant variant,
                               Render::Creature::CreatureLOD lod)
    -> std::unique_ptr<Render::GL::Mesh> {
  if (variant == HumanoidBodyVariant::Clean ||
      variant == HumanoidBodyVariant::BalearicSlinger ||
      variant == HumanoidBodyVariant::Woman || variant == HumanoidBodyVariant::Count ||
      lod == Render::Creature::CreatureLOD::Culled) {
    return nullptr;
  }
  bool const detailed = lod == Render::Creature::CreatureLOD::Full;
  BeardMesh out;
  out.append(beard(variant, detailed));
  if (variant == HumanoidBodyVariant::FullBeard ||
      variant == HumanoidBodyVariant::MustacheBeard) {
    out.append(moustache(variant == HumanoidBodyVariant::MustacheBeard, detailed));
  }
  return std::make_unique<Render::GL::Mesh>(out.vertices, out.indices);
}

} // namespace Render::Humanoid
