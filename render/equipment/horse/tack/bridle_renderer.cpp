#include "render/equipment/horse/tack/bridle_renderer.h"

#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

#include "render/equipment/equipment_submit.h"
#include "render/equipment/horse/horse_attachment_archetype.h"
#include "render/equipment/horse/tack/tack_mesh.h"
#include "render/frame/material_classification.h"
#include "render/geom/mesh.h"

namespace Render::GL {

namespace {

constexpr std::uint8_t k_bridle_slot = 0U;
constexpr std::uint8_t k_ring_slot = 1U;

// A unit-radius wire loop in the cheek plane, shared by both ends of the bit.
auto make_bit_ring() -> std::unique_ptr<Mesh> {
  constexpr unsigned sides = 12;
  constexpr unsigned section = 4;
  constexpr float step = 2.0F * std::numbers::pi_v<float> / sides;
  constexpr QVector3D axis(1.0F, 0.0F, 0.0F);
  std::vector<Vertex> vertices;
  std::vector<unsigned> indices;
  vertices.reserve(sides * section);
  indices.reserve(sides * section * 6);
  for (unsigned i = 0; i < sides; ++i) {
    const float angle = step * static_cast<float>(i);
    const QVector3D radial(0.0F, std::cos(angle), std::sin(angle));
    for (const auto& n : {radial, axis, -radial, -axis}) {
      const auto p = 0.75F * radial + 0.25F * n;
      vertices.push_back({{p.x(), p.y(), p.z()}, {n.x(), n.y(), n.z()}});
    }
    const auto row = i * section;
    const auto next = (i + 1) % sides * section;
    for (unsigned j = 0; j < section; ++j) {
      const auto k = (j + 1) % section;
      indices.insert(indices.end(), {row + j, next + j, row + k});
      indices.insert(indices.end(), {next + j, next + k, row + k});
    }
  }
  return std::make_unique<Mesh>(vertices, indices);
}

auto make_browband() -> std::unique_ptr<Mesh> {
  std::array<QVector3D, 9> const path{{
      {-0.126F, 1.828F, 0.955F},
      {-0.143F, 1.857F, 0.994F},
      {-0.127F, 1.886F, 1.025F},
      {-0.086F, 1.904F, 1.058F},
      {0.0F, 1.915F, 1.080F},
      {0.086F, 1.904F, 1.058F},
      {0.127F, 1.886F, 1.025F},
      {0.143F, 1.857F, 0.994F},
      {0.126F, 1.828F, 0.955F},
  }};
  return make_tack_strap(
      path, horse_baseline_head_frame().origin, {0.0F, 0.8F, -0.6F}, 0.032F, 0.011F);
}

auto make_noseband() -> std::unique_ptr<Mesh> {
  std::array<QVector3D, 13> const path{{
      {0.0F, 1.563F, 1.096F},
      {-0.058F, 1.575F, 1.114F},
      {-0.077F, 1.595F, 1.137F},
      bridle_ring(-1.0F),
      {-0.076F, 1.642F, 1.196F},
      {-0.048F, 1.665F, 1.223F},
      {0.0F, 1.672F, 1.238F},
      {0.048F, 1.665F, 1.223F},
      {0.076F, 1.642F, 1.196F},
      bridle_ring(1.0F),
      {0.077F, 1.595F, 1.137F},
      {0.058F, 1.575F, 1.114F},
      {0.0F, 1.563F, 1.096F},
  }};
  return make_tack_strap(
      path, horse_baseline_head_frame().origin, {0.0F, 0.8F, -0.6F}, 0.034F, 0.012F);
}

auto make_headstall() -> std::unique_ptr<Mesh> {
  // Leave the eyes exposed. Both cheek pieces meet just behind the ears.
  std::array<QVector3D, 15> const path{{
      bridle_ring(-1.0F),
      {-0.115F, 1.669F, 1.104F},
      {-0.147F, 1.724F, 1.048F},
      {-0.158F, 1.781F, 0.993F},
      {-0.138F, 1.842F, 0.958F},
      {-0.122F, 1.894F, 0.943F},
      {-0.088F, 1.925F, 0.932F},
      {0.0F, 1.944F, 0.923F},
      {0.088F, 1.925F, 0.932F},
      {0.122F, 1.894F, 0.943F},
      {0.138F, 1.842F, 0.958F},
      {0.158F, 1.781F, 0.993F},
      {0.147F, 1.724F, 1.048F},
      {0.115F, 1.669F, 1.104F},
      bridle_ring(1.0F),
  }};
  return make_tack_strap(
      path, horse_baseline_head_frame().origin, {0.0F, 0.6F, 0.8F}, 0.024F, 0.011F);
}

} // namespace

auto bridle_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = [] {
    static const auto brow = make_browband();
    static const auto nose = make_noseband();
    static const auto cheeks = make_headstall();
    static const auto ring = make_bit_ring();
    RenderArchetypeBuilder builder("horse_bridle");
    for (auto* strap : {brow.get(), nose.get(), cheeks.get()}) {
      builder.add_palette_mesh(
          strap, {}, k_bridle_slot, nullptr, 1.0F, k_material_leather);
    }
    for (float side : {-1.0F, 1.0F}) {
      // Seat the loop on the outside face of the noseband.
      const auto centre = bridle_ring(side) - horse_baseline_head_frame().origin +
                          QVector3D(side * 0.006F, 0.0F, 0.0F);
      builder.add_palette_mesh(ring.get(),
                               box_local_model(centre, {0.032F, 0.032F, 0.032F}),
                               k_ring_slot,
                               nullptr,
                               1.0F,
                               k_material_metal);
    }
    return std::move(builder).build();
  }();
  return archetype;
}

auto bridle_fill_role_colors(const HorseVariant& variant,
                             QVector3D* out,
                             std::size_t max) -> std::uint32_t {
  if (max < k_bridle_role_count) {
    return 0;
  }
  out[k_bridle_slot] = variant.tack_color * 0.48F;
  out[k_ring_slot] = {0.78F, 0.52F, 0.205F};
  return k_bridle_role_count;
}

auto bridle_make_static_attachment(std::uint16_t socket_bone_index,
                                   std::uint8_t base_role_byte,
                                   const HorseAttachmentFrame& bind_pose_frame)
    -> Render::Creature::StaticAttachmentSpec {
  auto spec = make_static_attachment_spec_from_horse_renderer(
      bridle_archetype(), socket_bone_index, bind_pose_frame);
  spec.palette_role_remap[k_bridle_slot] = base_role_byte;
  spec.palette_role_remap[k_ring_slot] =
      static_cast<std::uint8_t>(base_role_byte + k_ring_slot);
  return spec;
}

void BridleRenderer::submit(const DrawContext& ctx,
                            const HorseBodyFrames& frames,
                            const HorseVariant& variant,
                            const HorseAnimationContext&,
                            EquipmentBatch& batch) {
  std::array<QVector3D, k_bridle_role_count> palette{};
  bridle_fill_role_colors(variant, palette.data(), palette.size());
  append_horse_attachment_archetype(
      batch, ctx, frames.head, bridle_archetype(), palette);
}

} // namespace Render::GL
