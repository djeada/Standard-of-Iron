#include "render/equipment/armor/commander_regalia.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/equipment/armor/sheet_mesh.h"
#include "render/equipment/armor/torso_local_archetype_utils.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/generated_equipment.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

enum RegaliaPaletteSlot : std::uint8_t {
  k_cloth_slot = 0U,
  k_trim_slot = 1U,
};

auto waist_below_torso() -> float {
  auto const& frames = Render::Humanoid::humanoid_bind_body_frames();
  return frames.waist.origin.y() - frames.torso.origin.y();
}

auto build_belt() -> RenderArchetype {
  float const belt_y = waist_below_torso() + 0.025F;
  RenderArchetypeBuilder builder{"commander_regalia_belt"};
  add_generated_equipment_primitive(
      builder,
      generated_ellipsoid(
          {0.0F, belt_y, 0.0F}, {0.195F, 0.037F, 0.125F}, k_cloth_slot, 1.0F, 1));
  add_generated_equipment_primitive(
      builder,
      generated_box(
          {0.0F, belt_y, 0.127F}, {0.037F, 0.028F, 0.008F}, k_trim_slot, 1.0F, 2));
  for (int const side : {-1, 1}) {
    for (int i = 1; i <= 3; ++i) {
      float const x = static_cast<float>(side * i) * 0.044F;
      add_generated_equipment_primitive(
          builder,
          generated_sphere(
              {x, belt_y, 0.128F - 0.15F * std::abs(x)}, 0.008F, k_trim_slot, 1.0F, 2));
    }
  }
  return std::move(builder).build();
}

// Half-width, half-depth and forward shift of the tunic skirt this far above
// the waist. The straps lie on it.
struct SkirtSection {
  float h;
  float width;
  float depth;
  float center_z;
};
constexpr std::array<SkirtSection, 5> k_skirt{{
    {-0.242F, 0.264F, 0.179F, 0.069F},
    {-0.132F, 0.245F, 0.170F, 0.037F},
    {-0.040F, 0.227F, 0.155F, 0.009F},
    {0.035F, 0.187F, 0.127F, 0.000F},
    {0.100F, 0.160F, 0.099F, 0.000F},
}};

auto skirt_point(float angle, float h, float clearance) -> QVector3D {
  std::size_t i = 0;
  while (i + 2U < k_skirt.size() && h > k_skirt[i + 1U].h) {
    ++i;
  }
  auto const& a = k_skirt[i];
  auto const& b = k_skirt[i + 1U];
  float const t = std::clamp((h - a.h) / (b.h - a.h), 0.0F, 1.0F);
  auto mix = [t](float from, float to) {
    return from + (to - from) * t;
  };
  return {(mix(a.width, b.width) + clearance) * std::sin(angle),
          h,
          mix(a.center_z, b.center_z) +
              (mix(a.depth, b.depth) + clearance) * std::cos(angle)};
}

constexpr int k_strap_count = 18;
constexpr float k_strap_top = 0.042F;
constexpr float k_strap_clearance = 0.0125F;

auto strap_sheet(int strap, float top, float bottom, float share, float clearance)
    -> std::unique_ptr<Mesh> {
  SheetGrid grid;
  grid.columns = 5;
  grid.rows = 7;
  for (int row = 0; row < grid.rows; ++row) {
    float const v = static_cast<float>(row) / static_cast<float>(grid.rows - 1);
    for (int col = 0; col < grid.columns; ++col) {
      float const u = static_cast<float>(col) / static_cast<float>(grid.columns - 1);
      float const across = 2.0F * u - 1.0F;
      float const angle = (static_cast<float>(strap) + 0.5F + 0.5F * share * across) *
                          2.0F * std::numbers::pi_v<float> /
                          static_cast<float>(k_strap_count);
      // A padded strap is proud along its middle.
      float const crown = 0.0035F * (1.0F - across * across);
      grid.positions.push_back(
          skirt_point(angle, top + (bottom - top) * v, clearance + crown));
      grid.uvs.emplace_back(u, v);
    }
  }
  return make_thick_sheet_mesh(grid, true, 0.006F);
}

auto build_straps(CommanderRegaliaStyle style, const char* name) -> RenderArchetype {
  bool const archer = style == CommanderRegaliaStyle::Marcellus ||
                      style == CommanderRegaliaStyle::Hasdrubal;
  float const bottom = k_strap_top - (archer ? 0.185F : 0.225F);
  auto const length_id = static_cast<std::uint64_t>(archer ? 1U : 0U);
  QMatrix4x4 from_waist;
  from_waist.translate(0.0F, waist_below_torso(), 0.0F);

  RenderArchetypeBuilder builder{name};
  auto& cache = SharedGeometryCache::instance();
  for (int strap = 0; strap < k_strap_count; ++strap) {
    auto const id = length_id * k_strap_count + static_cast<std::uint64_t>(strap);
    builder.add_palette_mesh(
        cache.get_or_build(geometry_key("equipment/commander_straps/leather", id),
                           [=] {
                             return strap_sheet(
                                 strap, k_strap_top, bottom, 0.86F, k_strap_clearance);
                           }),
        from_waist,
        k_cloth_slot,
        nullptr,
        1.0F,
        1);
    builder.add_palette_mesh(
        cache.get_or_build(geometry_key("equipment/commander_straps/tip", id),
                           [=] {
                             return strap_sheet(strap,
                                                bottom + 0.030F,
                                                bottom - 0.004F,
                                                0.90F,
                                                k_strap_clearance + 0.0030F);
                           }),
        from_waist,
        k_trim_slot,
        nullptr,
        1.0F,
        2);
    float const middle = (static_cast<float>(strap) + 0.5F) * 2.0F *
                         std::numbers::pi_v<float> / static_cast<float>(k_strap_count);
    QVector3D const stud = skirt_point(middle, bottom + 0.075F, k_strap_clearance);
    add_generated_equipment_primitive(
        builder,
        generated_sphere(stud + QVector3D(0.0F, waist_below_torso(), 0.0F),
                         0.0088F,
                         k_trim_slot,
                         1.0F,
                         2));
  }
  return std::move(builder).build();
}

} // namespace

auto commander_belt_archetype() -> const RenderArchetype& {
  static const RenderArchetype belt = build_belt();
  return belt;
}

auto commander_regalia_archetype(CommanderRegaliaStyle style)
    -> const RenderArchetype& {
  static const RenderArchetype fabius =
      build_straps(CommanderRegaliaStyle::Fabius, "commander_regalia_fabius");
  static const RenderArchetype scipio =
      build_straps(CommanderRegaliaStyle::Scipio, "commander_regalia_scipio");
  static const RenderArchetype marcellus =
      build_straps(CommanderRegaliaStyle::Marcellus, "commander_regalia_marcellus");
  static const RenderArchetype hanno =
      build_straps(CommanderRegaliaStyle::Hanno, "commander_regalia_hanno");
  static const RenderArchetype hasdrubal =
      build_straps(CommanderRegaliaStyle::Hasdrubal, "commander_regalia_hasdrubal");
  static const RenderArchetype hannibal =
      build_straps(CommanderRegaliaStyle::Hannibal, "commander_regalia_hannibal");
  switch (style) {
  case CommanderRegaliaStyle::Fabius:
    return fabius;
  case CommanderRegaliaStyle::Scipio:
    return scipio;
  case CommanderRegaliaStyle::Marcellus:
    return marcellus;
  case CommanderRegaliaStyle::Hanno:
    return hanno;
  case CommanderRegaliaStyle::Hasdrubal:
    return hasdrubal;
  case CommanderRegaliaStyle::Hannibal:
    return hannibal;
  }
  return fabius;
}

auto commander_regalia_make_static_attachments(CommanderRegaliaStyle style,
                                               std::uint16_t torso_socket_bone_index,
                                               const CommanderRegaliaRoles& roles)
    -> std::array<Render::Creature::StaticAttachmentSpec, 2> {
  auto const& frames = Render::Humanoid::humanoid_bind_body_frames();
  TorsoLocalFrame const torso_local =
      make_torso_local_frame(QMatrix4x4{}, frames.torso);
  float const waist_y = frames.waist.origin.y();
  auto const metal = static_cast<std::uint8_t>(
      roles.metal | Render::Creature::k_role_polished_metal_flag);

  auto belt = Render::Equipment::build_static_attachment({
      .archetype = &commander_belt_archetype(),
      .socket_bone_index = torso_socket_bone_index,
      .unit_local_pose_at_bind = torso_local.world,
  });
  belt.palette_role_remap[k_cloth_slot] = roles.belt;
  belt.palette_role_remap[k_trim_slot] = metal;
  fit_armor_over_tunic(belt);

  // The straps move with the skirt beneath them: the same falloff from the
  // pelvis to the thighs as the tunic hem.
  auto straps = Render::Equipment::build_static_attachment({
      .archetype = &commander_regalia_archetype(style),
      .socket_bone_index =
          static_cast<std::uint16_t>(Render::Humanoid::HumanoidBone::Pelvis),
      .unit_local_pose_at_bind = torso_local.world,
  });
  straps.palette_role_remap[k_cloth_slot] = roles.strap;
  straps.palette_role_remap[k_trim_slot] = metal;
  straps.drape = {
      .enabled = true,
      .pelvis_bone = static_cast<std::uint16_t>(Render::Humanoid::HumanoidBone::Pelvis),
      .leg_l_bone = static_cast<std::uint16_t>(Render::Humanoid::HumanoidBone::HipL),
      .leg_r_bone = static_cast<std::uint16_t>(Render::Humanoid::HumanoidBone::HipR),
      .top_y = waist_y + 0.026F,
      .bottom_y = waist_y - 0.077F,
      .leg_share = 0.75F,
      .leg_share_at_side = 0.245F,
      .leg_crossfade_half_width = 0.104F,
  };
  return {belt, straps};
}

} // namespace Render::GL
