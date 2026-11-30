#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <ranges>
#include <span>

#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/owner_registry.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/style_palette.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/entity/archer_renderer_common.h"
#include "render/entity/skirmisher_renderer.h"
#include "render/equipment/material_palette.h"
#include "render/equipment/register_equipment_internal.h"
#include "render/frame/draw_context.h"

namespace Render::GL {
namespace {

constexpr QVector3D k_blue{0.24F, 0.47F, 0.87F};
constexpr QVector3D k_green{0.38F, 0.75F, 0.24F};

TEST(NationMaterialPalette, UniformDyesKeepOwnerHueAndNationDifferences) {
  constexpr std::array nations{Nation::k_roman_materials,
                               Nation::k_carthage_materials,
                               Nation::k_gallic_materials,
                               Nation::k_iberian_materials,
                               Nation::k_sepulcher_materials};
  for (const auto& owner : {k_blue, k_green}) {
    std::array<QVector3D, nations.size()> dyes{};
    std::size_t index = 0;
    for (const auto& nation : nations) {
      auto palette = make_humanoid_palette(owner, 42U);
      ArcherStyleConfig style;
      Nation::apply_materials(style, nation);
      Humanoid::apply_uniform_palette(palette, style, owner);
      const float signed_hue = palette.cloth.z() - palette.cloth.y();
      EXPECT_GT(owner == k_blue ? signed_hue : -signed_hue, 0.10F);
      const auto existing_dyes = std::span(dyes).first(index);
      EXPECT_EQ(std::ranges::find(existing_dyes, palette.cloth), existing_dyes.end());
      dyes[index++] = palette.cloth;
    }
  }
}

TEST(NationMaterialPalette, OwnerTintChangesClothAndPreservesWoodAndMetal) {
  ArcherStyleConfig style;
  Nation::apply_materials(style, Nation::k_carthage_materials);
  style.wood_color = Nation::k_carthage_materials.timber;
  constexpr QVector3D blue{0.1F, 0.2F, 0.9F};
  constexpr QVector3D red{0.9F, 0.2F, 0.1F};
  auto blue_palette = make_humanoid_palette(blue, 42U);
  auto red_palette = make_humanoid_palette(red, 42U);
  Humanoid::apply_uniform_palette(blue_palette, style, blue);
  Humanoid::apply_uniform_palette(red_palette, style, red);
  EXPECT_NE(red_palette.cloth, blue_palette.cloth);
  EXPECT_EQ(red_palette.wood, blue_palette.wood);
  EXPECT_EQ(red_palette.metal, blue_palette.metal);
}

TEST(NationMaterialPalette, MilitaryCloaksShowTheOwnerHue) {
  using namespace EquipmentRegistration;
  const std::array fill_cloak_colors{&roman_cloak_role_colors,
                                     &carthage_cloak_role_colors,
                                     &sepulcher_cloak_role_colors};
  for (const auto fill : fill_cloak_colors) {
    for (const auto& owner : {k_blue, k_green}) {
      HumanoidVariant variant{};
      variant.palette = make_humanoid_palette(owner, 42U);
      std::array<QVector3D, 2> roles{};
      ASSERT_EQ(fill(&variant, roles.data(), 0, roles.size()), roles.size());
      const float hue = roles[0].z() - roles[0].y();
      EXPECT_GT(owner == k_blue ? hue : -hue, 0.10F);
      // The clasp is the kit's metal, worn by the equipment shading, never
      // the owner's dye.
      EXPECT_LT((roles[1] - variant.palette.metal).length(), 0.2F);
    }
  }
}

TEST(NationMaterialPalette, SlingersAndVelitesUseTheWorldOwnersDyeInTheirGear) {
  Game::Session::SessionContext session;
  auto& owners = session.owners();
  using Game::Systems::OwnerType;
  owners.register_owner_with_id(1, OwnerType::AI);
  owners.register_owner_with_id(2, OwnerType::AI);
  owners.set_owner_color(1, k_blue.x(), k_blue.y(), k_blue.z());
  owners.set_owner_color(2, k_green.x(), k_green.y(), k_green.z());

  auto* entity = session.world().create_entity();
  auto* unit = entity->add_component<Engine::Core::UnitComponent>();
  DrawContext ctx{};
  ctx.entity = entity;
  ctx.world_view = Render::WorldView::of(session);

  EntityRendererRegistry registry;
  register_skirmisher_renderers(registry);
  for (const auto key : {"troops/carthage/slinger", "troops/roman/velites"}) {
    SCOPED_TRACE(key);
    const auto* renderer = dynamic_cast<const HumanoidRendererBase*>(
        registry.get_preparer(registry.get_handle(key)));
    ASSERT_NE(renderer, nullptr);
    const auto& spec = renderer->visual_spec();
    const auto* asset =
        Render::Creature::Pipeline::CreatureAssetRegistry::instance().resolve(spec);
    ASSERT_NE(asset, nullptr);
    const auto* archetype =
        Render::Creature::ArchetypeRegistry::instance().get(spec.archetype_id);
    ASSERT_NE(archetype, nullptr);

    for (int owner_id : {1, 2}) {
      unit->owner_id = owner_id;
      HumanoidVariant variant{};
      renderer->get_variant(ctx, 42U, variant);
      const auto& palette = variant.palette;
      const float hue = palette.cloth.z() - palette.cloth.y();
      EXPECT_GT(owner_id == 1 ? hue : -hue, 0.10F);

      std::array<QVector3D, 32> roles{};
      auto count = asset->fill_role_colors(&variant, roles.data(), roles.size());
      const auto base_count = count;
      for (std::size_t i = 0; i < archetype->extra_role_color_fn_count; ++i) {
        count = archetype->extra_role_color_fns[i](
            &variant, roles.data(), count, roles.size());
      }
      ASSERT_GT(count, base_count);
      const auto gear_colors = std::span(roles).subspan(base_count, count - base_count);
      EXPECT_NE(std::ranges::find(gear_colors, palette.cloth), gear_colors.end());
      EXPECT_NE(std::ranges::find(gear_colors, palette.team_cloth), gear_colors.end());
    }
  }
}

} // namespace
} // namespace Render::GL
