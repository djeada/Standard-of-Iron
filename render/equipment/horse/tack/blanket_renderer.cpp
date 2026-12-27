#include "render/equipment/horse/tack/blanket_renderer.h"

#include <array>
#include <cmath>

#include "render/equipment/equipment_submit.h"
#include "render/equipment/horse/horse_attachment_archetype.h"
#include "render/frame/material_classification.h"
#include "render/frame/render_archetype.h"
#include "render/geom/sheet_mesh.h"

namespace Render::GL {

namespace {

enum BlanketPaletteSlot : std::uint8_t {
  k_blanket_slot = 0U,
};

// A single draped cloth, measured at stations from the croup to the withers.
// Each section runs from one hem over the spine to the opposite hem.
auto make_saddlecloth() -> std::unique_ptr<Mesh> {
  struct Section {
    float z;
    float spine_y;
    float width;
    float hem_y;
  };
  constexpr std::array<Section, 8> sections{{
      {-0.505F, 1.575F, 0.323F, 1.145F},
      {-0.445F, 1.602F, 0.334F, 1.080F},
      {-0.345F, 1.615F, 0.332F, 1.048F},
      {-0.245F, 1.604F, 0.299F, 1.045F},
      {-0.120F, 1.566F, 0.267F, 1.048F},
      {0.045F, 1.538F, 0.274F, 1.060F},
      {0.190F, 1.551F, 0.279F, 1.115F},
      {0.250F, 1.575F, 0.270F, 1.185F},
  }};
  auto const origin = horse_baseline_back_center_frame().origin;
  SheetGrid grid;
  constexpr int half_rows = 6;
  grid.columns = static_cast<int>(sections.size());
  grid.rows = 2 * half_rows + 1;
  for (int r = -half_rows; r <= half_rows; ++r) {
    auto const side = r < 0 ? -1.0F : 1.0F;
    auto const row = static_cast<std::size_t>(std::abs(r));
    for (auto const& s : sections) {
      // The upper fold rests on the back. The lower fold hangs almost
      // vertically, clear of the moving legs, with a tucked front corner.
      std::array<QVector2D, half_rows + 1> const section{
          {{0.0F, s.spine_y},
           {0.51F * s.width, s.spine_y - 0.015F},
           {0.83F * s.width, s.spine_y - 0.082F},
           {0.98F * s.width, s.spine_y - 0.187F},
           {s.width, 1.247F},
           // Turn the fabric under at the start of the woven hem.
           {s.width + 0.011F, std::lerp(s.spine_y, s.hem_y, 0.916F)},
           {s.width + 0.006F, s.hem_y}}};
      auto const& p = section[row];
      float const u =
          (s.z - sections.front().z) / (sections.back().z - sections.front().z);
      float const drop = (s.spine_y - p.y()) / (s.spine_y - s.hem_y);
      float const fold = drop * drop * (0.008F * std::sin(u * 15.0F));
      grid.positions.push_back(
          QVector3D(side * (p.x() + fold), p.y(), s.z - 0.034F * u * drop) - origin);
      // Reuse the cloak's woven edge, without its long, free-hanging motion.
      grid.uvs.emplace_back(28.0F + u, drop);
    }
  }
  return make_thick_sheet_mesh(grid, false, 0.012F);
}

} // namespace

auto blanket_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    static const auto cloth = make_saddlecloth();
    RenderArchetypeBuilder builder("horse_blanket");
    builder.add_palette_mesh(
        cloth.get(), {}, k_blanket_slot, nullptr, 1.0F, k_material_cloth);
    return std::move(builder).build();
  }();
  return archetype;
}

auto blanket_fill_role_colors(const HorseVariant& variant,
                              QVector3D* out,
                              std::size_t max) -> std::uint32_t {
  if (max < k_blanket_role_count) {
    return 0;
  }
  out[k_blanket_slot] = variant.blanket_color * 0.68F;
  return k_blanket_role_count;
}

auto blanket_make_static_attachment(std::uint16_t socket_bone_index,
                                    std::uint8_t base_role_byte,
                                    const HorseAttachmentFrame& bind_pose_frame)
    -> Render::Creature::StaticAttachmentSpec {
  auto spec = make_static_attachment_spec_from_horse_renderer(
      blanket_archetype(), socket_bone_index, bind_pose_frame);
  spec.palette_role_remap[k_blanket_slot] = base_role_byte;
  return spec;
}

void BlanketRenderer::submit(const DrawContext& ctx,
                             const HorseBodyFrames& frames,
                             const HorseVariant& variant,
                             const HorseAnimationContext&,
                             EquipmentBatch& batch) {
  std::array<QVector3D, k_blanket_role_count> palette{};
  blanket_fill_role_colors(variant, palette.data(), palette.size());
  append_horse_attachment_archetype(
      batch, ctx, frames.back_center, blanket_archetype(), palette);
}

} // namespace Render::GL
