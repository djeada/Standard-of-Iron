#include <QVector3D>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <string>

#include "animation/bpat/bpat_reader.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/default_content.h"
#include "game/systems/nation_registry.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/spawn_type.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/gpu/creature_mesh_library.h"
#include "render/creature/humanoid/asset/facial_hair_catalog.h"
#include "render/creature/humanoid/asset/humanoid_beard_mesh.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/creature_asset_init.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/frame/world_view.h"
#include "render/geom/detail_levels.h"
#include "render/geom/rigged_mesh.h"
#include "render/scene/scene_renderer.h"

namespace {

using namespace Render::GL;

// What a version of a mesh covers, whatever order its triangles are in and whichever
// way round they are wound.
struct Surface {
  std::size_t triangles{0};
  double area{0.0};
  QVector3D middle;
};

auto surface_of(const RiggedMesh& mesh, const DetailLevel& level) -> Surface {
  Surface surface;
  const auto corner = [&](std::uint32_t i) {
    const auto& at = mesh.get_vertices()[mesh.get_indices()[i]].position_bone_local;
    return QVector3D(at[0], at[1], at[2]);
  };
  for (std::uint32_t i = level.first_index; i < level.first_index + level.index_count;
       i += 3U) {
    const QVector3D a = corner(i);
    const QVector3D b = corner(i + 1U);
    const QVector3D c = corner(i + 2U);
    if (a == b || b == c || c == a) {
      continue;
    }
    const float area = 0.5F * QVector3D::crossProduct(b - a, c - a).length();
    ++surface.triangles;
    surface.area += area;
    surface.middle += (a + b + c) * (area / 3.0F);
  }
  surface.middle /= static_cast<float>(std::max(surface.area, 1.0e-9));
  return surface;
}

} // namespace

namespace {

auto add_every_troop(Engine::Core::World& world, std::size_t nation_limit) -> void {
  auto& nations = Game::Systems::NationRegistry::instance();
  int owner_id = 1;
  for (const auto& nation : nations.get_all_nations()) {
    if (static_cast<std::size_t>(owner_id) > nation_limit) {
      break;
    }
    for (int type = 0; type <= static_cast<int>(Game::Units::TroopType::Wolf); ++type) {
      const auto troop = static_cast<Game::Units::TroopType>(type);
      const auto profile =
          Game::Systems::TroopProfileService::instance().get_profile(nation.id, troop);
      if (profile.visuals.renderer_id.empty()) {
        continue;
      }
      auto* entity = world.create_entity();
      auto* unit = entity->add_component<Engine::Core::UnitComponent>();
      unit->spawn_type = Game::Units::spawn_typeFromTroopType(troop);
      unit->nation_id = nation.id;
      unit->owner_id = owner_id;
      unit->health = 100;
      unit->max_health = 100;
      entity->add_component<Engine::Core::TransformComponent>();
      auto* renderable = entity->add_component<Engine::Core::RenderableComponent>();
      renderable->renderer_id = profile.visuals.renderer_id;
      renderable->visible = true;
    }
    ++owner_id;
  }
}

auto prewarmed_renderer(Renderer& renderer,
                        Engine::Core::World& world,
                        std::size_t nation_limit = SIZE_MAX) -> bool {
  if (!renderer.initialize()) {
    return false;
  }
  add_every_troop(world, nation_limit);
  renderer.set_world_view(
      Render::WorldView::of(Game::Session::SessionContext::active()));
  renderer.prewarm_unit_templates(&world);
  Render::Creature::set_runtime_bake_forbidden(false);
  return true;
}

void load_default_content() {
  auto& nations = Game::Systems::NationRegistry::instance();
  nations.clear();
  Game::Systems::initialize_default_content(nations);
  Game::Systems::TroopProfileService::instance().clear();
  Game::Systems::TroopProfileService::instance().prime();
}

} // namespace

TEST(CreatureMeshPack, ShippedPacksCoverOneNationsTroops) {
  load_default_content();
  // Exercise bare bodies even when no earlier test registered a beard.
  constexpr auto k_base = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  ASSERT_NE(Render::Humanoid::body_variant_archetype(
                k_base, Render::Humanoid::HumanoidBodyVariant::FullBeard),
            k_base);
  CreatureMeshLibrary::instance().clear();
  Renderer renderer(Render::ShaderQuality::None);
  Engine::Core::World world;
  ASSERT_TRUE(prewarmed_renderer(renderer, world, 1U));
  EXPECT_EQ(renderer.rigged_mesh_cache().meshes_not_in_packs(), 0U);
  std::size_t named = 0;
  renderer.rigged_mesh_cache().for_each_named_mesh(
      [&](const std::string&, const RiggedMesh&, std::uint32_t) { ++named; });
  EXPECT_GT(named, 10U);
}

TEST(CreatureSpeciesPrewarm, EverySpeciesBodyIsReadyBeforePlay) {
  load_default_content();
  Renderer renderer(Render::ShaderQuality::None);
  Engine::Core::World world;
  ASSERT_TRUE(prewarmed_renderer(renderer, world, 1U));

  auto const& archetypes = Render::Creature::ArchetypeRegistry::instance();
  auto& handles =
      Render::Creature::Pipeline::CreatureRenderAssetHandleRegistry::instance();
  std::size_t checked = 0;
  for (std::size_t index = 0; index < archetypes.size(); ++index) {
    const auto* archetype =
        archetypes.get(static_cast<Render::Creature::ArchetypeId>(index));
    if (archetype == nullptr || archetype->bake_attachment_count != 0U) {
      continue;
    }
    const auto* handle = handles.get(handles.get_or_create(
        Render::Creature::Pipeline::k_invalid_creature_asset, archetype->id));
    if (handle == nullptr || !handle->valid()) {
      continue;
    }
    for (const auto& playback : handle->playback) {
      if (playback.blob == nullptr || playback.frame_count == 0U) {
        continue;
      }
      const auto key = Render::Creature::Pipeline::rigged_asset_key(
          *handle, Render::Creature::CreatureLOD::Full, playback.blob->species_id());
      EXPECT_NE(renderer.rigged_mesh_cache().find_rigged_asset(key), nullptr)
          << archetype->debug_name << " has no rigged body after the prewarm";
      ++checked;
      break;
    }
  }
  EXPECT_GE(checked, 4U);
}

TEST(CreatureMeshPack, ShippedPacksCoverEveryTroopOfEveryNation) {
  load_default_content();
  ASSERT_FALSE(Game::Systems::NationRegistry::instance().get_all_nations().empty());

  auto& library = CreatureMeshLibrary::instance();
  library.clear();
  ASSERT_GT(library.size(), 0U)
      << "assets/meshes/*.rmpk are missing; build bake_creature_assets";

  Renderer shipped(Render::ShaderQuality::None);
  Engine::Core::World shipped_world;
  ASSERT_TRUE(prewarmed_renderer(shipped, shipped_world));
  EXPECT_EQ(shipped.rigged_mesh_cache().meshes_not_in_packs(), 0U)
      << "bodies or equipment the packs do not have";

  library.start_empty();
  Renderer fresh(Render::ShaderQuality::None);
  Engine::Core::World fresh_world;
  ASSERT_TRUE(prewarmed_renderer(fresh, fresh_world));
  library.clear();

  std::size_t compared = 0;
  std::size_t with_versions = 0;
  fresh.rigged_mesh_cache().for_each_named_mesh(
      [&](const std::string& key, const RiggedMesh& mesh, std::uint32_t) {
        if (mesh.index_count() == 0U) {
          return;
        }
        const auto baked = library.load(key);
        ASSERT_NE(baked, nullptr) << key;
        const Surface now = surface_of(mesh, mesh.levels()[0]);
        const Surface then = surface_of(*baked, baked->levels()[0]);
        // Those without any area are not packed.
        ASSERT_LE(then.triangles, now.triangles) << key << " is stale";
        ASSERT_GE(then.triangles, now.triangles * 95U / 100U) << key << " is stale";
        ASSERT_NEAR(then.area, now.area, 1.0e-3 * now.area) << key << " is stale";
        ASSERT_LT((then.middle - now.middle).length(), 1.0e-3F) << key << " is stale";
        ++compared;
        with_versions += baked->levels().count() > 3U ? 1U : 0U;
      });
  EXPECT_GT(compared, 100U);
  EXPECT_GT(with_versions, compared * 9U / 10U);
}
