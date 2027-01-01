#include "render/creature/humanoid/humanoid_species.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "render/creature/humanoid/asset/humanoid_hand_mesh.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/runtime/humanoid_pose_diagnostics.h"
#include "render/creature/humanoid/schema/blend_profile.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"

namespace Render::Humanoid {

namespace {

namespace RCP = Render::Creature::Pipeline;

auto humanoid_loadout_pose(const Creature::CreatureSpec& spec,
                           Creature::CreatureLOD lod,
                           std::span<const Creature::StaticAttachmentSpec> items)
    -> RCP::LoadoutPose {
  auto const hands = hand_pose_for_loadout(spec, lod, items);
  return {hands.cache_key(), [hands](auto& body, auto const& model, auto bind) {
            apply_hand_pose(body, model, bind, hands);
          }};
}

auto humanoid_bind() noexcept -> std::span<const QMatrix4x4> {
  return Render::Humanoid::humanoid_bind_palette();
}

auto humanoid_fill_roles(const void* variant,
                         QVector3D* out,
                         std::size_t max_roles) -> std::uint32_t {
  const auto& v = *static_cast<const Render::GL::HumanoidVariant*>(variant);
  std::array<QVector3D, Render::Humanoid::k_humanoid_role_count> filled{};
  Render::Humanoid::fill_humanoid_role_colors(v, filled);
  const auto n = std::min(filled.size(), max_roles);
  for (std::size_t i = 0; i < n; ++i) {
    out[i] = filled[i];
  }
  return static_cast<std::uint32_t>(n);
}

void describe_humanoid_assets(std::span<RCP::CreatureAsset> assets) {
  auto describe = [&](RCP::CreatureAssetId id, std::string_view debug_name) {
    auto& asset = assets[id];
    asset.id = id;
    asset.kind = RCP::CreatureKind::Humanoid;
    asset.bpat_species_id = id;
    asset.debug_name = debug_name;
    if (id == RCP::k_skeleton_humanoid_asset) {
      asset.spec = &skeleton_humanoid_creature_spec();
      asset.body_variant_spec = nullptr;
    } else {
      asset.spec = &humanoid_creature_spec();
      asset.body_variant_spec = &humanoid_creature_spec_for_body_variant;
    }
    asset.topology = &asset.spec->topology;
    asset.blend_profile = &k_humanoid_blend_profile;
    asset.body_pose_probe = &record_humanoid_body_pose;
    asset.role_count = static_cast<std::uint8_t>(k_humanoid_role_count);
    asset.max_bones = static_cast<std::uint8_t>(k_bone_count);
    asset.bind_palette = &humanoid_bind;
    asset.fill_role_colors = &humanoid_fill_roles;
  };
  describe(RCP::k_humanoid_asset, "humanoid.v1");
  describe(RCP::k_humanoid_sword_asset, "humanoid.sword_ready.v1");
  describe(RCP::k_humanoid_spear_asset, "humanoid.spear_ready.v1");
  describe(RCP::k_skeleton_humanoid_asset, "humanoid.skeleton.v1");
  describe(RCP::k_caster_humanoid_asset, "humanoid.caster.v1");
  describe(RCP::k_stave_caster_humanoid_asset, "humanoid.stave_caster.v1");
}

constexpr std::array<std::size_t, 2> k_humanoid_foot_bones{
    static_cast<std::size_t>(HumanoidBone::FootL),
    static_cast<std::size_t>(HumanoidBone::FootR)};

} // namespace

auto humanoid_species_contract() noexcept -> const RCP::SpeciesContract& {
  static const RCP::SpeciesContract contract{
      .kind = RCP::CreatureKind::Humanoid,
      .role_count = static_cast<std::uint8_t>(k_humanoid_role_count),
      .material_id = 0,
      .bind_palette = &humanoid_bind,
      .foot_bones = k_humanoid_foot_bones,
      .describe_assets = &describe_humanoid_assets,
      .default_asset = RCP::k_humanoid_asset,
      .loadout_pose = &humanoid_loadout_pose,
  };
  return contract;
}

} // namespace Render::Humanoid
