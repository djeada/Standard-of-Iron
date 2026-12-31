#include "tests/render/creature/humanoid_prepare/prepare_test_support.h"

#include <QMatrix4x4>
#include <QVector4D>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/map/biome_settings.h"
#include "game/map/ground_type.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/nation_id.h"
#include "game/units/spawn_type.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/runtime_context.h"
#include "render/creature/render_request.h"
#include "render/entity/registry.h"
#include "render/frame/draw_context.h"
#include "render/frame/world_view.h"
#include "render/geom/rigged_mesh.h"
#include "tests/support/movement_test_access.h"

namespace HumanoidTest {

auto test_runtime(std::uint32_t frame_index)
    -> Render::Humanoid::HumanoidRuntimeContext& {
  thread_local Render::Humanoid::HumanoidRuntimeContext runtime;
  runtime.frame_index = frame_index;
  return runtime;
}

auto find_archetype_id(std::string_view debug_name) -> Render::Creature::ArchetypeId {
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto find_registered = [&registry, debug_name] {
    for (std::size_t i = 0; i < registry.size(); ++i) {
      auto const id = static_cast<Render::Creature::ArchetypeId>(i);
      auto const* desc = registry.get(id);
      if (desc != nullptr && desc->debug_name == debug_name) {
        return id;
      }
    }
    return Render::Creature::k_invalid_archetype;
  };
  if (auto const id = find_registered(); id != Render::Creature::k_invalid_archetype) {
    return id;
  }

  Render::GL::EntityRendererRegistry renderer_registry;
  Render::GL::register_built_in_entity_renderers(renderer_registry);
  auto const renderer = renderer_registry.get(std::string(debug_name));
  if (renderer) {
    Engine::Core::StandaloneEntity entity_scratch(1);
    Engine::Core::Entity& entity = entity_scratch.entity();
    entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.entity = &entity;
    ctx.force_single_soldier = true;
    ctx.allow_template_cache = false;
    CountingSubmitter sink;
    renderer(ctx, sink);
  }
  return find_registered();
}

namespace {

struct RenderCounts {
  int meshes{0};
  int rigged_calls{0};
  std::vector<std::uint32_t> role_color_counts;
};

auto render_counts(const char* renderer_id,
                   Game::Units::SpawnType spawn_type,
                   Game::Systems::NationID nation_id,
                   bool moving) -> RenderCounts {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return {};
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return {};
  }
  unit->spawn_type = spawn_type;
  unit->nation_id = nation_id;
  if (moving) {
    auto* movement = entity.add_component<Engine::Core::MovementComponent>();
    EXPECT_NE(movement, nullptr);
    if (movement == nullptr) {
      return {};
    }
    MovementTestAccess::walk_to(entity, 2.0F, 0.0F);
    MovementTestAccess::set_vx(*movement, 1.0F);
    MovementTestAccess::set_vz(*movement, 0.0F);
  }
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  return {
      .meshes = sink.meshes,
      .rigged_calls = sink.rigged_calls,
      .role_color_counts = std::move(sink.role_color_counts),
  };
}

} // namespace

auto render_bow_mesh_count(const char* renderer_id,
                           Game::Units::SpawnType spawn_type,
                           Game::Systems::NationID nation_id,
                           bool moving) -> int {
  auto const counts = render_counts(renderer_id, spawn_type, nation_id, moving);
  EXPECT_GT(counts.rigged_calls, 0);
  int visible_bow_count = counts.meshes;
  if (visible_bow_count == 0 && !counts.role_color_counts.empty()) {
    auto const max_roles = *std::max_element(counts.role_color_counts.begin(),
                                             counts.role_color_counts.end());
    if (max_roles > Render::Humanoid::k_humanoid_role_count) {
      visible_bow_count = 1;
    }
  }
  return visible_bow_count;
}

auto render_runtime_mesh_count(const char* renderer_id,
                               Game::Units::SpawnType spawn_type,
                               Game::Systems::NationID nation_id,
                               bool moving) -> int {
  auto const counts = render_counts(renderer_id, spawn_type, nation_id, moving);
  EXPECT_GT(counts.rigged_calls, 0);
  return counts.meshes;
}

ScopedFlatTerrain::ScopedFlatTerrain(float height) {
  auto& terrain = Game::Map::TerrainService::instance();
  std::vector<float> const heights(9, height);
  std::vector<Game::Map::TerrainType> const terrain_types(9,
                                                          Game::Map::TerrainType::Flat);
  terrain.restore_from_serialized(
      3, 3, 1.0F, heights, terrain_types, {}, {}, {}, Game::Map::BiomeSettings{});
}

ScopedFlatTerrain::~ScopedFlatTerrain() {
  Game::Map::TerrainService::instance().clear();
}

void CountingSubmitter::rigged(const Render::GL::RiggedCreatureCmd& cmd) {
  ++rigged_calls;
  if (cmd.worn != nullptr) {
    ++dressed_calls;
    worn_meshes.push_back(cmd.worn);
  }
  role_color_counts.push_back(cmd.role_color_count);
  rigged_meshes.push_back(cmd.mesh);
  rigged_world_y.push_back(cmd.world.column(3).y());
  float min_world_y = std::numeric_limits<float>::infinity();
  if (cmd.mesh != nullptr && cmd.bone_palette != nullptr) {
    for (const auto& vertex : cmd.mesh->get_vertices()) {
      QVector4D const bone_local(vertex.position_bone_local[0],
                                 vertex.position_bone_local[1],
                                 vertex.position_bone_local[2],
                                 1.0F);
      QVector4D skinned_local(0.0F, 0.0F, 0.0F, 0.0F);
      for (int i = 0; i < 4; ++i) {
        float const weight = vertex.bone_weights[i];
        if (weight <= 0.0F) {
          continue;
        }
        auto const bone_index = static_cast<std::uint32_t>(vertex.bone_indices[i]);
        if (bone_index >= cmd.bone_count) {
          continue;
        }
        skinned_local += (cmd.bone_palette[bone_index] * bone_local) * weight;
      }
      min_world_y =
          std::min(min_world_y, cmd.world.map(skinned_local.toVector3D()).y());
    }
  }
  rigged_mesh_min_world_y.push_back(min_world_y);
  last_bone_palette = cmd.bone_palette;
  last_bone_palette_copy.assign(cmd.bone_palette, cmd.bone_palette + cmd.bone_count);
  rigged_bone_palettes.push_back(last_bone_palette_copy);
}

void MotionProbeSubmitter::rigged(const Render::GL::RiggedCreatureCmd& cmd) {
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  bones.clear();
  for (std::size_t b = 0; b < std::min<std::size_t>(cmd.bone_count, bind.size()); ++b) {
    QMatrix4x4 skin = cmd.bone_palette[b];
    if (cmd.palette_frames_resident && cmd.bone_palette_next != nullptr) {
      float const weight = std::clamp(cmd.palette_lerp, 0.0F, 1.0F);
      for (int i = 0; i < 16; ++i) {
        skin.data()[i] +=
            (cmd.bone_palette_next[b].constData()[i] - skin.constData()[i]) * weight;
      }
    }
    bones.push_back(cmd.world * skin * bind[b]);
  }
}

} // namespace HumanoidTest
