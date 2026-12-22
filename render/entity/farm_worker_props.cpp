#include "render/entity/farm_worker_props.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <cstdint>
#include <utility>
#include <vector>

#include "render/creature/humanoid/asset/bind_skeleton.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/entity/farm_meshes.h"
#include "render/equipment/attachment_builder.h"
#include "render/equipment/humanoid_attachment_archetype.h"
#include "render/equipment/humanoid_equipment_archetype.h"
#include "render/equipment/render_archetype_registry.h"
#include "render/frame/render_archetype.h"
#include "render/geom/garment_shell.h"
#include "render/geom/primitives.h"

namespace Render::GL {
namespace {

enum StrawSlot : std::uint8_t {
  k_straw_slot = 0U,
  k_straw_shade_slot = 1U,
  k_band_slot = 2U,
};
constexpr std::uint8_t k_straw_role_count = 2U;

auto build_sun_hat(bool tilted) -> RenderArchetype {
  // The brim curves up from the bound edge. The crown clears the pulled
  // back hair all the way to the part, including on the larger crop.
  static const auto straw = make_garment_shell({{0.000F, 0.241F, 0.234F},
                                                {0.005F, 0.245F, 0.238F},
                                                {0.012F, 0.239F, 0.232F},
                                                {0.021F, 0.203F, 0.199F},
                                                {0.030F, 0.163F, 0.162F},
                                                {0.035F, 0.141F, 0.144F},
                                                {0.048F, 0.134F, 0.139F},
                                                {0.066F, 0.126F, 0.130F},
                                                {0.083F, 0.111F, 0.113F},
                                                {0.096F, 0.087F, 0.091F},
                                                {0.105F, 0.053F, 0.056F},
                                                {0.109F, 0.019F, 0.020F}},
                                               40,
                                               2,
                                               true);
  static const auto ribbon = make_garment_shell({{0.032F, 0.153F, 0.156F},
                                                 {0.037F, 0.149F, 0.151F},
                                                 {0.045F, 0.141F, 0.146F},
                                                 {0.056F, 0.137F, 0.141F},
                                                 {0.060F, 0.130F, 0.134F}},
                                                36,
                                                1);
  static const auto distant = make_garment_shell({{0.000F, 0.241F, 0.234F},
                                                  {0.011F, 0.241F, 0.234F},
                                                  {0.036F, 0.139F, 0.144F},
                                                  {0.072F, 0.121F, 0.125F},
                                                  {0.097F, 0.084F, 0.086F},
                                                  {0.108F, 0.025F, 0.026F}},
                                                 16,
                                                 1,
                                                 true);

  QMatrix4x4 position;
  if (tilted) {
    position.translate(0.0F, -0.012F, 0.118F);
    position.rotate(60.0F, 1.0F, 0.0F, 0.0F);
  } else {
    position.translate(0.0F, 0.064F, 0.0F);
    position.rotate(-2.0F, 1.0F, 0.0F, 0.0F);
  }
  RenderArchetypeBuilder builder(tilted ? "farm_sun_hat_tilted" : "farm_sun_hat");
  builder.add_palette_mesh(straw.get(), position, k_straw_slot);
  builder.add_palette_mesh(ribbon.get(), position, k_band_slot);
  auto edge = position;
  edge.translate(0.0F, 0.005F, 0.0F);
  edge.scale(0.246F, 0.006F, 0.239F);
  builder.add_palette_mesh(get_unit_cylinder(40), edge, k_straw_shade_slot);
  builder.use_lod(RenderArchetypeLod::Minimal);
  builder.add_palette_mesh(distant.get(), position, k_straw_slot);
  return std::move(builder).build();
}

auto sun_hat_archetype() -> const RenderArchetype& {
  static const auto archetype = build_sun_hat(false);
  return archetype;
}

auto tilted_sun_hat_archetype() -> const RenderArchetype& {
  static const auto archetype = build_sun_hat(true);
  return archetype;
}

auto wheat_sheaf_archetype() -> const RenderArchetype& {
  static const RenderArchetype archetype = []() {
    RenderArchetypeBuilder builder("farm_wheat_sheaf");
    const FarmMesh::Sheaf bundle{{0.0F, -0.19F, 0.0F}, {0.0F, 0.21F, 0.0F}, 0.094F};
    bundle.add_to(builder, k_straw_slot, k_straw_shade_slot);
    return std::move(builder).build();
  }();
  return archetype;
}

auto head_attachment(const RenderArchetype& archetype,
                     std::uint8_t base_role) -> Render::Creature::StaticAttachmentSpec {
  const auto& bind = Render::Humanoid::humanoid_bind_body_frames();
  auto spec = Render::Equipment::build_static_attachment({
      .archetype = &archetype,
      .socket_bone_index =
          static_cast<std::uint16_t>(Render::Humanoid::HumanoidBone::Head),
      .unit_local_pose_at_bind =
          make_humanoid_attachment_transform_scaled(QMatrix4x4{},
                                                    bind.head,
                                                    QVector3D(0.0F, 0.0F, 0.0F),
                                                    QVector3D(1.0F, 1.0F, 1.0F)),
  });
  spec.palette_role_remap[k_straw_slot] = base_role;
  spec.palette_role_remap[k_straw_shade_slot] =
      static_cast<std::uint8_t>(base_role + 1U);
  spec.palette_role_remap[k_band_slot] = Render::Humanoid::k_humanoid_leather_dark_role;
  return spec;
}

auto sun_hat_attachments(std::uint8_t base_role)
    -> std::vector<Render::Creature::StaticAttachmentSpec> {
  return {head_attachment(sun_hat_archetype(), base_role)};
}

auto tilted_sun_hat_attachments(std::uint8_t base_role)
    -> std::vector<Render::Creature::StaticAttachmentSpec> {
  return {head_attachment(tilted_sun_hat_archetype(), base_role)};
}

auto wheat_sheaf_attachments(std::uint8_t base_role)
    -> std::vector<Render::Creature::StaticAttachmentSpec> {
  constexpr auto k_socket = Render::Humanoid::HumanoidSocket::GripL;
  constexpr auto k_bone = Render::Humanoid::HumanoidBone::HandL;
  auto spec = Render::Equipment::build_socket_static_attachment({
      .archetype = &wheat_sheaf_archetype(),
      .socket_bone_index = static_cast<std::uint16_t>(k_bone),
      .bind_bone_transform =
          Render::Humanoid::humanoid_bind_palette()[static_cast<std::size_t>(k_bone)],
      .bind_socket_transform = Render::Humanoid::bind_socket_transform(k_socket),
      .mesh_from_socket = QMatrix4x4{},
  });
  spec.palette_role_remap[k_straw_slot] = base_role;
  spec.palette_role_remap[k_straw_shade_slot] =
      static_cast<std::uint8_t>(base_role + 1U);
  return {spec};
}

auto straw_role_colors(const void* variant_void,
                       QVector3D* out,
                       std::uint32_t base_count,
                       std::size_t max_count) -> std::uint32_t {
  if (variant_void == nullptr || max_count < base_count + k_straw_role_count) {
    return base_count;
  }

  const auto& variant = *static_cast<const HumanoidVariant*>(variant_void);
  const float bleach = 0.88F + (variant.pattern_seed * 0.22F);
  out[base_count] = QVector3D(0.79F, 0.70F, 0.47F) * bleach;
  out[base_count + 1U] = QVector3D(0.61F, 0.52F, 0.34F) * bleach;
  return base_count + k_straw_role_count;
}

auto register_prop(EquipmentCategory category,
                   const char* id,
                   HumanoidEquipmentContribution::BuildAttachmentsFn build)
    -> EquipmentHandle {
  auto& registry = EquipmentRegistry::instance();
  registry.register_equipment_id(category, id);
  const auto handle = registry.resolve_handle(category, id);
  if (handle != k_invalid_equipment_handle) {
    register_humanoid_equipment_contribution(handle,
                                             {.build_attachments = build,
                                              .append_role_colors = &straw_role_colors,
                                              .role_count = k_straw_role_count});
  }
  return handle;
}

} // namespace

void register_farm_worker_prop_archetypes() {
  auto& registry = RenderArchetypeRegistry::instance();
  registry.register_archetype("farm_sun_hat", [] { (void)sun_hat_archetype(); });
  registry.register_archetype("farm_sun_hat_tilted",
                              [] { (void)tilted_sun_hat_archetype(); });
  registry.register_archetype("farm_wheat_sheaf",
                              [] { (void)wheat_sheaf_archetype(); });

  registry.register_archetype("farm_worker_props", [] { (void)farm_worker_props(); });
}

auto farm_worker_props() -> const FarmWorkerProps& {
  static const FarmWorkerProps props = []() {
    FarmWorkerProps result{};
    result.sun_hat =
        register_prop(EquipmentCategory::Helmet, "farm_sun_hat", &sun_hat_attachments);
    result.tilted_sun_hat = register_prop(
        EquipmentCategory::Helmet, "farm_sun_hat_tilted", &tilted_sun_hat_attachments);
    result.wheat_sheaf = register_prop(
        EquipmentCategory::Weapon, "farm_wheat_sheaf", &wheat_sheaf_attachments);
    return result;
  }();
  return props;
}

} // namespace Render::GL
