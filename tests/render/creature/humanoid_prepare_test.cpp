

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <gtest/gtest.h>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "animation/action_manifest.h"
#include "animation/ambient_pose_manifest.h"
#include "animation/attack_pose_manifest.h"
#include "animation/bpat/bpat_format.h"
#include "animation/clip_manifest.h"
#include "animation/guard_manifest.h"
#include "animation/hold_pose_manifest.h"
#include "animation/intent_manifest.h"
#include "animation/layout_manifest.h"
#include "animation/locomotion_manifest.h"
#include "animation/micro_variation_manifest.h"
#include "animation/mounted_pose_manifest.h"
#include "animation/playback_manifest.h"
#include "animation/posture_pose_manifest.h"
#include "animation/selection_manifest.h"
#include "animation/state_manifest.h"
#include "animation/transition_manifest.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "game/formation/unit_layout.h"
#include "game/formation/unit_layout_state_system.h"
#include "game/map/biome_settings.h"
#include "game/map/bridge_geometry.h"
#include "game/map/ground_type.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/units/commander_catalog.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_catalog.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/asset/humanoid_beard_mesh.h"
#include "render/creature/humanoid/asset/humanoid_face_mesh.h"
#include "render/creature/humanoid/asset/humanoid_manifest.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/pipeline/humanoid_playback.h"
#include "render/creature/humanoid/runtime/combat_root_smoothing.h"
#include "render/creature/humanoid/runtime/frame_control.h"
#include "render/creature/humanoid/runtime/humanoid_pose_policies.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/instance_state.h"
#include "render/creature/humanoid/runtime/pose_controller.h"
#include "render/creature/humanoid/runtime/pose_primitives.h"
#include "render/creature/humanoid/runtime/prepare.h"
#include "render/creature/humanoid/runtime/runtime_context.h"
#include "render/creature/humanoid/runtime/runtime_stats.h"
#include "render/creature/humanoid/runtime/skeleton_evaluator.h"
#include "render/creature/humanoid/runtime/unit_layout_spacing.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/creature/pipeline/corpse_sink.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/creature_pipeline.h"
#include "render/creature/pipeline/creature_render_state.h"
#include "render/creature/pipeline/humanoid_animation_selection.h"
#include "render/creature/pipeline/preparation_common.h"
#include "render/creature/pipeline/prepared_submit.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/pose_intent.h"
#include "render/creature/render_request.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/creature/species/animation_state_components.h"
#include "render/entity/nations/equipment_loadout_catalog.h"
#include "render/entity/registry.h"
#include "render/entity/selection_ring_layout.h"
#include "render/equipment/armor/arm_guards_renderer.h"
#include "render/equipment/armor/armor_heavy_carthage.h"
#include "render/equipment/armor/armor_light_carthage.h"
#include "render/equipment/armor/carthage_shoulder_cover.h"
#include "render/equipment/armor/cloak_renderer.h"
#include "render/equipment/armor/roman_armor.h"
#include "render/equipment/armor/roman_greaves.h"
#include "render/equipment/armor/roman_shoulder_cover.h"
#include "render/equipment/armor/tool_belt_renderer.h"
#include "render/equipment/armor/work_apron_renderer.h"
#include "render/equipment/equipment_registry.h"
#include "render/equipment/helmets/carthage_heavy_helmet.h"
#include "render/equipment/helmets/hair_bun.h"
#include "render/equipment/helmets/historical_helmets.h"
#include "render/equipment/helmets/roman_heavy_helmet.h"
#include "render/equipment/helmets/roman_light_helmet.h"
#include "render/equipment/weapons/bow_renderer.h"
#include "render/equipment/weapons/quiver_renderer.h"
#include "render/equipment/weapons/roman_scutum.h"
#include "render/equipment/weapons/shield_carthage.h"
#include "render/equipment/weapons/spear_renderer.h"
#include "render/equipment/weapons/sword_renderer.h"
#include "render/frame/role_color_palette.h"
#include "render/frame/submitter.h"
#include "render/frame/world_view.h"
#include "render/geom/rigged_mesh.h"
#include "render/scene/template_recorder.h"
#include "tests/support/movement_test_access.h"

namespace {

constexpr std::uint32_t k_roman_senator_role_count = 6;
constexpr std::uint32_t k_carthage_dark_mage_role_count = 7;
constexpr std::uint32_t k_civilian_pack_role_count = 3;
constexpr std::uint32_t k_roman_builder_tunic_role_count = 2;
constexpr std::uint32_t k_roman_civilian_mantle_role_count = 2;
constexpr std::uint32_t k_carthage_builder_headwrap_role_count = 1;
constexpr std::uint32_t k_carthage_builder_robes_role_count = 2;
constexpr std::uint32_t k_carthage_civilian_sash_role_count = 2;

auto test_runtime(std::uint32_t frame_index)
    -> Render::Humanoid::HumanoidRuntimeContext& {
  thread_local Render::Humanoid::HumanoidRuntimeContext runtime;
  runtime.frame_index = frame_index;
  return runtime;
}

class CountingSubmitter : public Render::GL::ISubmitter {
public:
  int rigged_calls{0};
  // Those that wear or carry something, and what.
  int dressed_calls{0};
  std::vector<const Render::GL::RiggedMesh*> worn_meshes;
  int meshes{0};
  std::vector<std::uint32_t> role_color_counts;
  std::vector<const Render::GL::RiggedMesh*> rigged_meshes;
  std::vector<float> rigged_world_y;
  std::vector<float> rigged_mesh_min_world_y;
  std::vector<std::vector<QMatrix4x4>> rigged_bone_palettes;
  const QMatrix4x4* last_bone_palette{nullptr};
  std::vector<QMatrix4x4> last_bone_palette_copy;
  void mesh(Render::GL::Mesh*,
            const QMatrix4x4&,
            const QVector3D&,
            Render::GL::Texture*,
            float,
            int) override {
    ++meshes;
  }
  void rigged(const Render::GL::RiggedCreatureCmd& cmd) override {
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
  void cylinder(
      const QVector3D&, const QVector3D&, float, const QVector3D&, float) override {}
  void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
  void healing_beam(const QVector3D&,
                    const QVector3D&,
                    const QVector3D&,
                    float,
                    float,
                    float,
                    float) override {}
  void healer_aura(const QVector3D&, const QVector3D&, float, float, float) override {}
  void combat_dust(const QVector3D&, const QVector3D&, float, float, float) override {}
  void stone_impact(const QVector3D&, const QVector3D&, float, float, float) override {}
  void mode_indicator(const QMatrix4x4&, int, const QVector3D&, float) override {}
};

TEST(HumanoidPrepare, MenOfEverySizeStandOnTheWalkOfAWall) {
  constexpr float k_walk = 3.6F;
  Game::Map::TerrainService const flat;
  for (float const size : {0.85F, 1.0F, 1.2F}) {
    QMatrix4x4 model;
    Render::Creature::Pipeline::ground_model_contact_to_surface(
        flat, model, 0.0F, size, 0.0F, k_walk);
    EXPECT_FLOAT_EQ(Render::Creature::Pipeline::model_world_origin(model).y(), k_walk)
        << "a man of size " << size;
  }
}

TEST(HumanoidPrepare, SeedMissingWearProfileIsDeterministic) {
  Render::GL::HumanoidVariant first{};
  Render::GL::HumanoidVariant second{};
  Render::GL::HumanoidVariant other{};

  Render::GL::seed_missing_humanoid_wear(first, 12345U);
  Render::GL::seed_missing_humanoid_wear(second, 12345U);
  Render::GL::seed_missing_humanoid_wear(other, 54321U);

  EXPECT_FLOAT_EQ(first.scarring, second.scarring);
  EXPECT_FLOAT_EQ(first.weathering, second.weathering);
  EXPECT_FLOAT_EQ(first.grime, second.grime);
  EXPECT_FLOAT_EQ(first.paint_lost, 0.0F) << "a fresh soldier has all his paint";
  EXPECT_FLOAT_EQ(first.pattern_seed, second.pattern_seed);
  EXPECT_GT(first.weathering, 0.0F);
  EXPECT_GT(first.grime, 0.0F);
  EXPECT_NE(first.pattern_seed, other.pattern_seed);
}

auto render_archer_role_color_count(const char* renderer_id) -> std::uint32_t {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return 0U;
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  CountingSubmitter sink;
  renderer(ctx, sink);

  EXPECT_GT(sink.rigged_calls, 0);
  if (sink.role_color_counts.empty()) {
    return 0U;
  }
  return *std::max_element(sink.role_color_counts.begin(),
                           sink.role_color_counts.end());
}

auto render_bow_mesh_count(const char* renderer_id,
                           Game::Units::SpawnType spawn_type,
                           Game::Systems::NationID nation_id,
                           bool moving) -> int {
  struct RenderCounts {
    int meshes{0};
    int rigged_calls{0};
    std::vector<std::uint32_t> role_color_counts;
  };

  auto render_counts = [&](const char* id,
                           Game::Units::SpawnType type,
                           Game::Systems::NationID nation,
                           bool is_moving) -> RenderCounts {
    Render::GL::EntityRendererRegistry registry;
    Render::GL::register_built_in_entity_renderers(registry);
    const auto renderer = registry.get(id);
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
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    EXPECT_NE(unit, nullptr);
    if (unit == nullptr) {
      return {};
    }
    unit->spawn_type = type;
    unit->nation_id = nation;
    if (is_moving) {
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
        .role_color_counts = sink.role_color_counts,
    };
  };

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

auto render_direct_bow_mesh_count(const char* renderer_id,
                                  Game::Units::SpawnType spawn_type,
                                  Game::Systems::NationID nation_id,
                                  bool hold_active) -> int {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return 0;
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
    return 0;
  }
  unit->spawn_type = spawn_type;
  unit->nation_id = nation_id;
  if (hold_active) {
    auto* hold = entity.add_component<Engine::Core::HoldModeComponent>();
    EXPECT_NE(hold, nullptr);
    if (hold == nullptr) {
      return 0;
    }
    hold->active = true;
    hold->kneel_entry_progress = 1.0F;
  }
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  EXPECT_GT(sink.rigged_calls, 0);
  return sink.meshes;
}

auto render_runtime_mesh_count(const char* renderer_id,
                               Game::Units::SpawnType spawn_type,
                               Game::Systems::NationID nation_id,
                               bool moving) -> int {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return 0;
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
    return 0;
  }
  unit->spawn_type = spawn_type;
  unit->nation_id = nation_id;
  if (moving) {
    auto* movement = entity.add_component<Engine::Core::MovementComponent>();
    EXPECT_NE(movement, nullptr);
    if (movement == nullptr) {
      return 0;
    }
    MovementTestAccess::walk_to(entity, 2.0F, 0.0F);
    MovementTestAccess::set_vx(*movement, 1.0F);
    MovementTestAccess::set_vz(*movement, 0.0F);
  }
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);

  EXPECT_GT(sink.rigged_calls, 0);
  return sink.meshes;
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

auto extra_role_color_count(Render::Creature::ArchetypeId archetype_id)
    -> std::uint32_t {
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const* desc = registry.get(archetype_id);
  EXPECT_NE(desc, nullptr);
  if (desc == nullptr) {
    return 0U;
  }
  EXPECT_GE(desc->extra_role_color_fn_count, 1U);
  if (desc->extra_role_color_fn_count == 0U) {
    return 0U;
  }

  Render::GL::HumanoidVariant variant{};
  variant.palette.cloth = QVector3D(0.8F, 0.1F, 0.1F);
  variant.palette.leather = QVector3D(0.4F, 0.28F, 0.16F);
  variant.palette.metal = QVector3D(0.7F, 0.7F, 0.72F);
  std::array<QVector3D, 64> roles{};
  std::uint32_t count = 0U;
  for (std::size_t i = 0; i < static_cast<std::size_t>(desc->extra_role_color_fn_count);
       ++i) {
    const auto fn = desc->extra_role_color_fns[i];
    if (fn == nullptr) {
      continue;
    }
    count = fn(&variant, roles.data(), count, roles.size());
  }
  return count;
}

auto lower_body_palette_moves_between(std::span<const QMatrix4x4> first,
                                      std::span<const QMatrix4x4> second) -> bool {
  using Render::Humanoid::HumanoidBone;

  constexpr std::array<HumanoidBone, 7> k_lower_body_bones{{
      HumanoidBone::Pelvis,
      HumanoidBone::HipL,
      HumanoidBone::KneeL,
      HumanoidBone::FootL,
      HumanoidBone::HipR,
      HumanoidBone::KneeR,
      HumanoidBone::FootR,
  }};

  for (auto const bone : k_lower_body_bones) {
    auto const index = static_cast<std::size_t>(bone);
    if (index >= first.size() || index >= second.size()) {
      return false;
    }
    if (first[index] != second[index]) {
      return true;
    }
  }
  return false;
}

auto moving_palette_changes_over_time(const char* renderer_id,
                                      Game::Units::SpawnType spawn_type,
                                      Game::Systems::NationID nation_id,
                                      bool use_motion_snapshot = false) -> bool {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return false;
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = use_motion_snapshot
                     ? entity.add_component<Engine::Core::MotionPresentationComponent>()
                     : nullptr;
  EXPECT_NE(unit, nullptr);
  EXPECT_NE(movement, nullptr);
  EXPECT_NE(transform, nullptr);
  if (unit == nullptr || movement == nullptr || transform == nullptr) {
    return false;
  }
  unit->spawn_type = spawn_type;
  unit->nation_id = nation_id;
  MovementTestAccess::walk_to(entity, 6.0F, 0.0F);
  MovementTestAccess::set_vx(*movement, 1.0F);
  MovementTestAccess::set_vz(*movement, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  if (motion != nullptr) {
    motion->initialized = true;
    motion->snapshot_valid = true;
    motion->set_state(Engine::Core::MotionPresentationState::Walk);
    motion->has_navigation_intent = true;
    motion->has_movement_target = true;
    motion->movement_target_x = 6.0F;
    motion->movement_target_z = 0.0F;
    motion->direction_x = 1.0F;
    motion->direction_z = 0.0F;
    motion->speed = 1.0F;
  }
  ctx.entity = &entity;

  ctx.animation_time = 0.10F;
  CountingSubmitter first_sink;
  renderer(ctx, first_sink);
  EXPECT_GT(first_sink.rigged_calls, 0);
  if (first_sink.rigged_bone_palettes.empty()) {
    return false;
  }

  Render::GL::begin_humanoid_frame();
  ctx.animation_time = 0.70F;
  CountingSubmitter second_sink;
  renderer(ctx, second_sink);
  EXPECT_GT(second_sink.rigged_calls, 0);
  if (second_sink.rigged_bone_palettes.empty()) {
    return false;
  }
  auto const comparable_count = std::min(first_sink.rigged_bone_palettes.size(),
                                         second_sink.rigged_bone_palettes.size());
  for (std::size_t i = 0; i < comparable_count; ++i) {
    if (lower_body_palette_moves_between(first_sink.rigged_bone_palettes[i],
                                         second_sink.rigged_bone_palettes[i])) {
      return true;
    }
  }
  return false;
}

auto render_builder_submission_count(const char* renderer_id,
                                     Game::Systems::NationID nation_id,
                                     bool constructing) -> int {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return 0;
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return 0;
  }
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = nation_id;

  if (constructing) {
    auto* builder = entity.add_component<Engine::Core::BuilderProductionComponent>();
    EXPECT_NE(builder, nullptr);
    if (builder == nullptr) {
      return 0;
    }
    builder->in_progress = true;
    builder->has_construction_site = true;
    builder->at_construction_site = true;
    builder->build_time = 10.0F;
    builder->time_remaining = 5.0F;
    builder->construction_site_x = 2.0F;
    builder->construction_site_z = 0.0F;
  }

  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  return sink.rigged_calls;
}

auto render_builder_unique_tool_mesh_count(
    const char* renderer_id, Game::Systems::NationID nation_id) -> std::size_t {
  Render::GL::reset_humanoid_runtime_context();

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return 0U;
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return 0U;
  }
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = nation_id;
  unit->render_individuals_per_unit_override = 12;

  auto* builder = entity.add_component<Engine::Core::BuilderProductionComponent>();
  EXPECT_NE(builder, nullptr);
  if (builder == nullptr) {
    return 0U;
  }
  builder->in_progress = true;
  builder->has_construction_site = true;
  builder->at_construction_site = true;
  builder->build_time = 10.0F;
  builder->time_remaining = 4.0F;
  builder->construction_site_x = 2.0F;
  builder->construction_site_z = 0.0F;

  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  EXPECT_GT(sink.rigged_calls, 0);

  return std::unordered_set(sink.worn_meshes.begin(), sink.worn_meshes.end()).size();
}

auto render_civilian_submission_count(const char* renderer_id,
                                      Game::Systems::NationID nation_id) -> int {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return 0;
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(2);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return 0;
  }
  unit->spawn_type = Game::Units::SpawnType::Civilian;
  unit->nation_id = nation_id;

  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  return sink.rigged_calls;
}

auto render_builder_bone_palette(const char* renderer_id,
                                 Game::Systems::NationID nation_id,
                                 bool constructing,
                                 float time_remaining) -> const QMatrix4x4* {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return nullptr;
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return nullptr;
  }
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = nation_id;

  if (constructing) {
    auto* builder = entity.add_component<Engine::Core::BuilderProductionComponent>();
    EXPECT_NE(builder, nullptr);
    if (builder == nullptr) {
      return nullptr;
    }
    builder->in_progress = true;
    builder->has_construction_site = true;
    builder->at_construction_site = true;
    builder->build_time = 10.0F;
    builder->time_remaining = time_remaining;
    builder->construction_site_x = 2.0F;
    builder->construction_site_z = 0.0F;
  }

  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  EXPECT_GT(sink.rigged_calls, 0);
  return sink.last_bone_palette;
}

auto request_bone_palette_copy(const Render::Creature::CreatureRenderRequest& request)
    -> std::vector<QMatrix4x4> {
  using Render::Creature::Pipeline::CreaturePipeline;

  CountingSubmitter sink;
  CreaturePipeline const pipeline;
  std::array<Render::Creature::CreatureRenderRequest, 1> requests{request};
  pipeline.submit_requests(requests, sink);

  EXPECT_GT(sink.rigged_calls, 0);
  return sink.last_bone_palette_copy;
}

auto submit_request_stats(const Render::Creature::CreatureRenderRequest& request)
    -> Render::Creature::Pipeline::SubmitStats {
  using Render::Creature::Pipeline::CreaturePipeline;

  CountingSubmitter sink;
  CreaturePipeline const pipeline;
  std::array<Render::Creature::CreatureRenderRequest, 1> requests{request};
  return pipeline.submit_requests(requests, sink);
}

auto max_matrix_delta(const QMatrix4x4& a, const QMatrix4x4& b) -> float {
  float delta = 0.0F;
  const float* av = a.constData();
  const float* bv = b.constData();
  for (int i = 0; i < 16; ++i) {
    delta = std::max(delta, std::abs(av[i] - bv[i]));
  }
  return delta;
}

struct ScopedFlatTerrain {
  explicit ScopedFlatTerrain(float height) {
    auto& terrain = Game::Map::TerrainService::instance();
    std::vector<float> const heights(9, height);
    std::vector<Game::Map::TerrainType> const terrain_types(
        9, Game::Map::TerrainType::Flat);
    terrain.restore_from_serialized(
        3, 3, 1.0F, heights, terrain_types, {}, {}, {}, Game::Map::BiomeSettings{});
  }

  ~ScopedFlatTerrain() { Game::Map::TerrainService::instance().clear(); }
};

auto render_builder_min_world_y(const char* renderer_id,
                                Game::Systems::NationID nation_id,
                                float terrain_height) -> float {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return std::numeric_limits<float>::infinity();
  }

  ScopedFlatTerrain const terrain(terrain_height);

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return std::numeric_limits<float>::infinity();
  }
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = nation_id;
  unit->render_individuals_per_unit_override = 1;

  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  EXPECT_NE(transform, nullptr);
  if (transform == nullptr) {
    return std::numeric_limits<float>::infinity();
  }
  transform->position.x = 0.35F;
  transform->position.y = 6.0F;
  transform->position.z = -0.2F;
  transform->scale.x = 0.5F;
  transform->scale.y = 0.5F;
  transform->scale.z = 0.5F;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  EXPECT_GT(sink.rigged_calls, 0);
  if (sink.rigged_mesh_min_world_y.empty()) {
    return std::numeric_limits<float>::infinity();
  }
  return sink.rigged_mesh_min_world_y.front();
}

class BeardRenderer : public Render::GL::HumanoidRendererBase {
public:
  BeardRenderer()
      : Render::GL::HumanoidRendererBase(make_visual_spec()) {}

  static auto make_visual_spec() -> Render::Creature::Pipeline::UnitVisualSpec {
    Render::Creature::Pipeline::UnitVisualSpec s{};
    s.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
    s.debug_name = "tests/beard_renderer";
    return s;
  }

  void get_variant(const Render::GL::DrawContext&,
                   std::uint32_t,
                   Render::GL::HumanoidVariant& v) const override {
    v.facial_hair.style = Render::GL::FacialHairStyle::FullBeard;
    v.facial_hair.color = QVector3D(0.20F, 0.14F, 0.10F);
    v.facial_hair.greyness = 0.10F;
  }
};

class BowReadyRegressionRenderer : public Render::GL::HumanoidRendererBase {
public:
  BowReadyRegressionRenderer()
      : Render::GL::HumanoidRendererBase(make_visual_spec()) {}

  static auto make_visual_spec() -> Render::Creature::Pipeline::UnitVisualSpec {
    using Render::Creature::AnimationStateId;
    using Render::Creature::ArchetypeDescriptor;
    using Render::Creature::ArchetypeRegistry;

    auto& registry = ArchetypeRegistry::instance();
    auto const* base_desc = registry.get(ArchetypeRegistry::k_humanoid_base);
    EXPECT_NE(base_desc, nullptr);

    Render::Creature::Pipeline::UnitVisualSpec s{};
    s.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
    s.debug_name = "tests/bow_ready_regression_renderer";
    if (base_desc == nullptr) {
      return s;
    }

    ArchetypeDescriptor desc = *base_desc;
    desc.debug_name = "tests/bow_ready_regression_archetype";
    auto const attack_bow_clip =
        desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::AttackBow)];
    desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::Idle)] = attack_bow_clip;
    desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::Hold)] = attack_bow_clip;
    s.archetype_id = registry.register_archetype(desc);
    return s;
  }
};

class ModelPrewarmRenderer : public Render::GL::HumanoidRendererBase {
public:
  ModelPrewarmRenderer()
      : Render::GL::HumanoidRendererBase(make_visual_spec()) {}

  static auto make_visual_spec() -> Render::Creature::Pipeline::UnitVisualSpec {
    Render::Creature::Pipeline::UnitVisualSpec s{};
    s.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
    s.debug_name = "tests/model_prewarm_renderer";
    s.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
    return s;
  }
};

TEST(HumanoidPrepare, PassIntentFromCtxIsShadowOnPrewarm) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  EXPECT_EQ(Render::Creature::Pipeline::pass_intent_from_ctx(ctx),
            Render::Creature::Pipeline::RenderPassIntent::Main);
  ctx.template_prewarm = true;
  EXPECT_EQ(Render::Creature::Pipeline::pass_intent_from_ctx(ctx),
            Render::Creature::Pipeline::RenderPassIntent::Shadow);
}

TEST(HumanoidPrepare, ShadowRowSubmitsZeroDrawCalls) {
  using namespace Render::Creature::Pipeline;

  CountingSubmitter sink;
  CreaturePreparationResult prep;
  Render::Creature::CreatureRenderRequest req{};
  req.archetype = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  req.state = Render::Creature::AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Full;
  req.pass = RenderPassIntent::Shadow;
  req.seed = 42U;
  req.world_already_grounded = true;
  prep.bodies.add_request(req);
  const auto stats = submit_preparation(prep, sink);

  EXPECT_EQ(stats.entities_submitted, 0U);
  EXPECT_EQ(sink.rigged_calls, 0);
  EXPECT_EQ(sink.meshes, 0);
}

TEST(HumanoidPrepare, MainRowStillSubmitsOneRiggedCall) {
  using namespace Render::Creature::Pipeline;

  CountingSubmitter sink;
  CreaturePreparationResult prep;
  Render::Creature::CreatureRenderRequest req{};
  req.archetype = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  req.state = Render::Creature::AnimationStateId::Idle;
  req.lod = Render::Creature::CreatureLOD::Full;
  req.pass = RenderPassIntent::Main;
  req.seed = 7U;
  req.world_already_grounded = true;
  prep.bodies.add_request(req);
  const auto stats = submit_preparation(prep, sink);

  EXPECT_EQ(stats.entities_submitted, 1U);
  EXPECT_GT(sink.rigged_calls + sink.meshes, 0);
}

TEST(HumanoidPrepare, TemplatePrewarmRenderWarmsTheModelCache) {
  ModelPrewarmRenderer const renderer;
  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->owner_id = 1;
  unit->max_health = 100;
  unit->health = 100;
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  transform->position = {0.0F, 0.0F, 0.0F};
  transform->rotation = {0.0F, 0.0F, 0.0F};
  transform->scale = {1.0F, 1.0F, 1.0F};
  auto* renderable = entity.add_component<Engine::Core::RenderableComponent>();
  renderable->renderer_id = "tests/model_prewarm_renderer";
  renderable->visible = true;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &entity;
  ctx.template_prewarm = true;
  ctx.force_single_soldier = true;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Minimal;

  Render::GL::TemplateRecorder recorder;
  recorder.rigged_mesh_cache().clear();
  Render::Creature::RuntimeBakeAllowScope const allow_prewarm_bakes;
  renderer.render(ctx, recorder);

  EXPECT_GT(recorder.rigged_mesh_cache().size(), 0U);
  EXPECT_TRUE(recorder.commands().empty());
}

TEST(HumanoidPrepare, PoseLayerNeverRunsDuringRuntimePreparation) {
  class PoseLayerRenderer final : public Render::GL::HumanoidRendererBase {
  public:
    PoseLayerRenderer()
        : Render::GL::HumanoidRendererBase(make_visual_spec()) {}

    static auto make_visual_spec() -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec s{};
      s.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      s.debug_name = "tests/pose_layer_renderer";
      s.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;

      s.animation_manifest.pose_policy =
          Render::Humanoid::HumanoidPosePolicy::SkeletonProportions;
      return s;
    }
  };

  PoseLayerRenderer const renderer;
  Render::GL::AnimationInputs const anim{};
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Render::GL::HumanoidPose pose{};
  pose.neck_base = QVector3D(0.0F, 1.4F, 0.0F);
  pose.head_pos = QVector3D(0.0F, 1.6F, 0.0F);
  const Render::GL::HumanoidPose untouched = pose;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      renderer, ctx, anim, test_runtime(0U), prep);

  ctx.template_prewarm = true;
  prep.clear();
  Render::Humanoid::prepare_humanoid_instances(
      renderer, ctx, anim, test_runtime(0U), prep);

  EXPECT_FLOAT_EQ(pose.head_pos.y(), untouched.head_pos.y());
  Render::Entity::apply_humanoid_pose_policy(
      Render::Humanoid::HumanoidPosePolicy::SkeletonProportions, {}, pose);
  EXPECT_LT(pose.head_pos.y(), untouched.head_pos.y());
}

TEST(WeaponPoseContinuity, FireballGestureStartsAndFinishesAtTheUncastPose) {
  auto sample = [](float phase, bool casting) {
    Render::GL::HumanoidPose pose{};
    pose.neck_base = {0.0F, 1.4F, 0.0F};
    pose.head_pos = {0.0F, 1.6F, 0.0F};
    pose.hand_r = {0.25F, 1.0F, 0.0F};
    pose.hand_l = {-0.25F, 1.0F, 0.0F};
    pose.elbow_r = {0.22F, 1.15F, 0.0F};
    pose.elbow_l = {-0.22F, 1.15F, 0.0F};
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.is_casting = casting;
    anim.inputs.cast_kind = Render::GL::CastVisualKind::Fireball;
    anim.attack_phase = phase;
    Render::Entity::HumanoidPosePolicyInputs inputs;
    inputs.animation = &anim;
    Render::Entity::apply_humanoid_pose_policy(
        Render::Humanoid::HumanoidPosePolicy::GravePriestCast, inputs, pose);
    return std::array{pose.hand_r,
                      pose.hand_l,
                      pose.elbow_r,
                      pose.elbow_l,
                      pose.head_pos,
                      pose.neck_base};
  };
  auto const rest = sample(0, false);
  for (float phase : {0.0F, 0.00001F, 0.99999F, 1.0F}) {
    auto const pose = sample(phase, true);
    for (std::size_t i = 0; i < rest.size(); ++i) {
      EXPECT_LT((pose[i] - rest[i]).length(), 0.0001F) << phase << ": " << i;
    }
  }
  EXPECT_GT((sample(0.52F, true)[0] - rest[0]).length(), 0.20F);
}

TEST(HumanoidPrepare, EveryPosePolicyResolvesToADefinitionThatMovesThePose) {
  Render::GL::HumanoidPose base{};
  base.neck_base = QVector3D(0.0F, 1.4F, 0.0F);
  base.head_pos = QVector3D(0.0F, 1.6F, 0.0F);
  base.hand_r = QVector3D(0.25F, 1.0F, 0.0F);
  base.hand_l = QVector3D(-0.25F, 1.0F, 0.0F);
  base.elbow_r = QVector3D(0.22F, 1.15F, 0.0F);
  base.elbow_l = QVector3D(-0.22F, 1.15F, 0.0F);

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_casting = true;
  anim.inputs.cast_kind = Render::GL::CastVisualKind::Fireball;
  anim.attack_phase = 0.5F;

  Render::Entity::HumanoidPosePolicyInputs inputs;
  inputs.animation = &anim;

  for (auto const policy : {Render::Humanoid::HumanoidPosePolicy::SkeletonProportions,
                            Render::Humanoid::HumanoidPosePolicy::HealerChannel,
                            Render::Humanoid::HumanoidPosePolicy::HealerStaff,
                            Render::Humanoid::HumanoidPosePolicy::GravePriestCast}) {
    Render::GL::HumanoidPose pose = base;
    Render::Entity::apply_humanoid_pose_policy(policy, inputs, pose);
    EXPECT_NE(pose.head_pos, base.head_pos)
        << "pose policy " << static_cast<int>(policy) << " left the pose untouched";
  }

  Render::GL::HumanoidPose cast = base;
  Render::Entity::apply_humanoid_pose_policy(
      Render::Humanoid::HumanoidPosePolicy::GravePriestCast, inputs, cast);

  Render::GL::HumanoidAnimationContext resting{};
  Render::Entity::HumanoidPosePolicyInputs resting_inputs;
  resting_inputs.animation = &resting;
  Render::GL::HumanoidPose idle = base;
  Render::Entity::apply_humanoid_pose_policy(
      Render::Humanoid::HumanoidPosePolicy::GravePriestCast, resting_inputs, idle);

  EXPECT_GT(cast.hand_r.z(), idle.hand_r.z())
      << "the grave priest must push his casting hand forward";
  EXPECT_GT(cast.hand_r.y(), idle.hand_r.y())
      << "the grave priest must raise his casting hand";
}

TEST(HumanoidPrepare, FacialHairSelectsABeardedBodyWithoutAnAttachment) {
  BeardRenderer const renderer;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;
  Render::GL::AnimationInputs const anim{};

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      renderer, ctx, anim, test_runtime(0U), prep);

  ASSERT_EQ(prep.bodies.requests().size(), 1U);

  auto const& req = prep.bodies.requests().front();
  EXPECT_NE(req.archetype, Render::Creature::ArchetypeRegistry::k_humanoid_base);

  auto const* desc = Render::Creature::ArchetypeRegistry::instance().get(req.archetype);
  ASSERT_NE(desc, nullptr);
  EXPECT_EQ(desc->bake_attachment_count, 0U)
      << "the beard belongs to the baked body, not to an attachment";
  EXPECT_EQ(
      desc->body_variant,
      static_cast<std::uint8_t>(Render::Humanoid::HumanoidBodyVariant::FullBeard));
  EXPECT_GE(req.role_color_count, Render::Humanoid::k_humanoid_role_count);
}

TEST(HumanoidPrepare, BuiltInArchersPreserveBowRoleColorsBeyondLegacyLimit) {
  EXPECT_GT(render_archer_role_color_count("troops/roman/archer"), 16U);
  EXPECT_GT(render_archer_role_color_count("troops/carthage/archer"), 16U);
}

TEST(HumanoidPrepare, IdleBreathingAdvancesEveryFrameAcrossTheLoopSeam) {
  using Render::Creature::Pipeline::humanoid_idle_breath_phase;
  constexpr float step = 1.0F / 60.0F;
  constexpr float cycle = Animation::k_humanoid_idle_breath_cycle_time;
  for (auto seed : {17U, 42U}) {
    float previous = Animation::humanoid_idle_breath_offset(seed);
    for (int frame = 1; frame <= static_cast<int>(cycle * 60.0F); ++frame) {
      float const phase =
          humanoid_idle_breath_phase(static_cast<float>(frame) * step, seed, false);
      EXPECT_NEAR(
          Animation::wrap_locomotion_phase(phase - previous), step / cycle, 1.0e-6F);
      previous = phase;
    }
    EXPECT_FLOAT_EQ(humanoid_idle_breath_phase(0.37F, seed, true), 0.37F);
    EXPECT_FLOAT_EQ(humanoid_idle_breath_phase(1.0F, seed, true), 0.0F);
  }
}

TEST(HumanoidPrepare, AmbientActionsBlendOverTheCorrectRestClipAndClock) {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  using Idle = Animation::HumanoidAmbientIdle;
  for (bool mounted : {false, true}) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.is_mounted = mounted;
    anim.idle_breath_phase = 0.63F;
    anim.ambient_idle_type = mounted ? Idle::RidingHandstand : Idle::InspectWeapon;
    anim.ambient_idle_phase = 0.12F;
    anim.ambient_idle_blend = 0.7F;
    UnitVisualSpec spec{};
    spec.kind = CreatureKind::Humanoid;
    spec.archetype_id =
        mounted ? ArchetypeRegistry::k_rider_base : ArchetypeRegistry::k_humanoid_base;
    auto const rest = mounted ? Animation::k_humanoid_riding_idle_clip
                              : Animation::k_humanoid_idle_clip;
    auto const action = mounted ? Animation::k_humanoid_riding_handstand_clip
                                : Animation::k_humanoid_idle_inspect_clip;
    auto const blend = resolve_humanoid_animation_selection(spec, anim, 3U);
    EXPECT_EQ(blend.clip_id, rest);
    EXPECT_FLOAT_EQ(blend.phase, anim.idle_breath_phase);
    EXPECT_EQ(blend.full_body_blend.clip_id, action);
    EXPECT_FLOAT_EQ(blend.full_body_blend.weight, anim.ambient_idle_blend);
    EXPECT_FLOAT_EQ(blend.full_body_blend.phase, anim.ambient_idle_phase);
    anim.ambient_idle_blend = 1.0F;
    auto const full = resolve_humanoid_animation_selection(spec, anim, 3U);
    EXPECT_EQ(full.clip_id, action);
    EXPECT_FLOAT_EQ(full.phase, anim.ambient_idle_phase);
  }
}

TEST(HumanoidPrepare, AmbientIdleVariantsAreSuppressedWhenIdleIsRemapped) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_clip_variant_for_state;
  auto& registry = Render::Creature::ArchetypeRegistry::instance();

  Render::GL::HumanoidAnimationContext anim{};
  anim.ambient_idle_type = Render::GL::AmbientIdleType::SitDown;
  anim.ambient_idle_blend = 1.0F;

  auto const base_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  ASSERT_EQ(registry.bpat_clip(base_id, AnimationStateId::Idle),
            Render::Creature::k_humanoid_idle_clip);
  EXPECT_EQ(humanoid_clip_variant_for_state(base_id, anim, AnimationStateId::Idle),
            Render::GL::ambient_idle_clip_variant(Render::GL::AmbientIdleType::SitDown))
      << "a plain humanoid should still get its ambient idle variant";

  auto const archer_id = find_archetype_id("troops/roman/archer");
  ASSERT_NE(archer_id, Render::Creature::k_invalid_archetype);
  ASSERT_NE(registry.bpat_clip(archer_id, AnimationStateId::Idle),
            Render::Creature::k_humanoid_idle_clip)
      << "test premise: archers remap Idle away from the idle clip";
  EXPECT_EQ(humanoid_clip_variant_for_state(archer_id, anim, AnimationStateId::Idle),
            0U)
      << "archers must fall back to variant 0 instead of indexing off the bow clip";

  auto const rider_id = Render::Creature::ArchetypeRegistry::k_rider_base;
  if (registry.bpat_clip(rider_id, AnimationStateId::Idle) !=
      Render::Creature::k_humanoid_idle_clip) {
    EXPECT_EQ(humanoid_clip_variant_for_state(rider_id, anim, AnimationStateId::Idle),
              0U)
        << "riders must not index ambient variants off the riding idle clip";
  }
}

TEST(HumanoidPrepare, BuiltInArchersIdleWithTheBowAtRest) {
  using Render::Creature::AnimationStateId;
  auto& registry = Render::Creature::ArchetypeRegistry::instance();

  for (auto const* key : {"troops/roman/archer", "troops/carthage/archer"}) {
    auto const archetype = find_archetype_id(key);
    ASSERT_NE(archetype, Render::Creature::k_invalid_archetype) << key;
    EXPECT_EQ(registry.bpat_clip(archetype, AnimationStateId::Idle),
              Render::Creature::k_humanoid_idle_bow_rest_clip)
        << key;
    EXPECT_NE(registry.bpat_clip(archetype, AnimationStateId::Idle),
              registry.bpat_clip(archetype, AnimationStateId::AttackBow))
        << key;
  }
}

TEST(HumanoidPrepare, CommanderBowRecoveryStartsAtTheReleasedDrawLength) {
  namespace Actions = Game::Systems::CombatActions;
  using namespace Engine::Core;
  StandaloneEntity scratch(42);
  auto& archer = scratch.entity();
  archer.add_component<UnitComponent>()->spawn_type =
      Game::Units::SpawnType::RomanFieldCommander;
  archer.add_component<CommanderComponent>()->fpv_controlled = true;
  auto* aim = archer.add_component<RpgCommanderAimComponent>();
  auto* action = archer.add_component<RpgCommanderActionComponent>();
  constexpr auto id = Actions::CombatActionId::RpgBowShot;
  auto const* definition = Actions::find_combat_action_definition(id);
  ASSERT_NE(definition, nullptr);
  float const release = Actions::action_event_normalized_time(
      *definition, Actions::CombatActionEventType::ProjectileRelease, 0.0F);
  ASSERT_GT(release, 0.0F);
  action->combat_action_id = static_cast<std::uint8_t>(id);
  action->action_running = true;
  action->normalized_action_time = release + 0.01F;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &archer;
  // A tired full draw and a partial draw can have the same power.
  aim->shot_power = RpgCommanderAimComponent::k_exhausted_shot_power;
  auto const recovery = [&](float draw) {
    aim->draw_progress = draw;
    auto const sample = Render::GL::sample_anim_state(ctx);
    EXPECT_TRUE(sample.has_authored_action_phase);
    EXPECT_FLOAT_EQ(Animation::bow_nock_depth(sample.authored_action_phase), 0.0F);
    return sample.authored_action_phase;
  };
  EXPECT_GT(recovery(0.0F), 0.85F);
  EXPECT_NEAR(recovery(0.50F), 0.75F, 0.02F);
  EXPECT_NEAR(recovery(1.0F), Animation::k_bow_anchor_phase, 0.02F);
  action->normalized_action_time = 1.0F;
  EXPECT_FLOAT_EQ(recovery(0.35F), 1.0F);
}

TEST(HumanoidPrepare, CommanderKeepsTheNextArrowNockedWhileStandingAndStepping) {
  using namespace Render::Creature;
  using Pipeline::resolve_humanoid_animation_selection;
  Pipeline::UnitVisualSpec spec{};
  spec.kind = Pipeline::CreatureKind::Humanoid;
  spec.archetype_id = find_archetype_id("troops/roman/archer");
  ASSERT_NE(spec.archetype_id, k_invalid_archetype);
  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.simulation_owns_root_motion = true;
  auto const ready = resolve_humanoid_animation_selection(spec, anim, 1U);
  EXPECT_EQ(ready.state, AnimationStateId::Idle);
  EXPECT_EQ(ready.clip_id, Animation::k_humanoid_attack_bow_clip);
  EXPECT_FLOAT_EQ(ready.phase, 0.0F);

  anim.inputs.time = 3.2F;
  anim.inputs.movement_state = MovementAnimationState::Walk;
  anim.gait.locomotion_presence = 1.0F;
  anim.gait.cycle_phase = 0.37F;
  auto const stepping = resolve_humanoid_animation_selection(spec, anim, 1U);
  EXPECT_EQ(stepping.clip_id, ready.clip_id);
  EXPECT_FLOAT_EQ(stepping.phase, 0.0F);
  EXPECT_EQ(stepping.upper_body_overlay.mode, PlaybackLayerMode::LegsOverlay);
  EXPECT_FLOAT_EQ(stepping.upper_body_overlay.phase, anim.gait.cycle_phase);
  anim.inputs.weapons_slung = true;
  EXPECT_NE(resolve_humanoid_animation_selection(spec, anim, 1U).clip_id,
            ready.clip_id);
}

TEST(HumanoidPrepare,
     MotionSnapshotDrivenInfantryMovementChangesVisibleLowerBodyPoseOverTime) {
  EXPECT_TRUE(moving_palette_changes_over_time("troops/roman/swordsman",
                                               Game::Units::SpawnType::Swordsman,
                                               Game::Systems::NationID::RomanRepublic,
                                               true));
  EXPECT_TRUE(moving_palette_changes_over_time("troops/roman/archer",
                                               Game::Units::SpawnType::Archer,
                                               Game::Systems::NationID::RomanRepublic,
                                               true));
  EXPECT_TRUE(moving_palette_changes_over_time("troops/roman/spearman",
                                               Game::Units::SpawnType::Spearman,
                                               Game::Systems::NationID::RomanRepublic,
                                               true));
}

TEST(HumanoidPrepare, PersistentEntitySwordsmanWalkRequestAdvancesPhaseOverTime) {
  class FixedSpecRenderer final : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::Pipeline::UnitVisualSpec spec)
        : Render::GL::HumanoidRendererBase(std::move(spec)) {}
  };

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const warm_renderer = registry.get("troops/roman/swordsman");
  ASSERT_TRUE(static_cast<bool>(warm_renderer));
  if (warm_renderer) {
    Render::GL::DrawContext warm_ctx{};
    warm_ctx.allow_template_cache = false;
    Engine::Core::StandaloneEntity warm_entity_scratch(997);
    Engine::Core::Entity& warm_entity = warm_entity_scratch.entity();
    auto* warm_unit =
        warm_entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    ASSERT_NE(warm_unit, nullptr);
    warm_unit->spawn_type = Game::Units::SpawnType::Swordsman;
    warm_unit->nation_id = Game::Systems::NationID::RomanRepublic;
    warm_ctx.entity = &warm_entity;
    CountingSubmitter warm_sink;
    warm_renderer(warm_ctx, warm_sink);
  }

  auto const archetype_id = find_archetype_id("troops/roman/swordsman");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "troops/roman/swordsman";
  spec.archetype_id = archetype_id;
  spec.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;
  FixedSpecRenderer owner(spec);

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  MovementTestAccess::walk_to(entity, 6.0F, 0.0F);
  MovementTestAccess::set_vx(*movement, 1.0F);
  MovementTestAccess::set_vz(*movement, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->initialized = true;
  motion->snapshot_valid = true;
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_navigation_intent = true;
  motion->has_movement_target = true;
  motion->movement_target_x = 6.0F;
  motion->movement_target_z = 0.0F;
  motion->direction_x = 1.0F;
  motion->direction_z = 0.0F;
  motion->speed = 1.0F;

  auto request_for_time = [&](float animation_time) {
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.allow_template_cache = false;
    ctx.force_humanoid_lod = true;
    ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;
    ctx.animation_time = animation_time;
    ctx.entity = &entity;
    auto const anim = Render::GL::sample_anim_state(ctx);
    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(0U), prep);
    EXPECT_FALSE(prep.bodies.requests().empty());
    return prep.bodies.requests().front();
  };

  constexpr float k_step = 1.0F / 60.0F;
  Render::Creature::CreatureRenderRequest first{};
  Render::Creature::CreatureRenderRequest second{};
  for (int frame = 0; frame <= 36; ++frame) {
    float const time = 0.10F + (k_step * static_cast<float>(frame));
    transform->position = {time, 0.0F, 0.0F};
    auto const request = request_for_time(time);
    Render::GL::begin_humanoid_frame();
    if (frame == 6) {
      first = request;
    }
    second = request;
  }

  EXPECT_EQ(first.state, Render::Creature::AnimationStateId::Walk);
  EXPECT_EQ(second.state, Render::Creature::AnimationStateId::Walk);
  EXPECT_NE(first.phase, second.phase);
}

TEST(HumanoidPrepare, StoppingAUnitBlendsTheStrideOutInsteadOfCutting) {
  class FixedSpecRenderer final : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::Pipeline::UnitVisualSpec spec)
        : Render::GL::HumanoidRendererBase(std::move(spec)) {}
  };

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const warm_renderer = registry.get("troops/roman/swordsman");
  ASSERT_TRUE(static_cast<bool>(warm_renderer));
  {
    Render::GL::DrawContext warm_ctx{};
    warm_ctx.allow_template_cache = false;
    Engine::Core::StandaloneEntity warm_entity_scratch(998);
    Engine::Core::Entity& warm_entity = warm_entity_scratch.entity();
    auto* warm_unit =
        warm_entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    ASSERT_NE(warm_unit, nullptr);
    warm_unit->spawn_type = Game::Units::SpawnType::Swordsman;
    warm_unit->nation_id = Game::Systems::NationID::RomanRepublic;
    warm_ctx.entity = &warm_entity;
    CountingSubmitter warm_sink;
    warm_renderer(warm_ctx, warm_sink);
  }

  auto const archetype_id = find_archetype_id("troops/roman/swordsman");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "troops/roman/swordsman";
  spec.archetype_id = archetype_id;
  spec.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;
  FixedSpecRenderer owner(spec);

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->initialized = true;
  motion->snapshot_valid = true;
  motion->direction_x = 0.0F;
  motion->direction_z = 1.0F;

  auto walk = [&]() {
    MovementTestAccess::walk_to(entity, 0.0F, 40.0F);
    MovementTestAccess::set_vx(*movement, 0.0F);
    MovementTestAccess::set_vz(*movement, 2.2F);
    motion->set_state(Engine::Core::MotionPresentationState::Walk);
    motion->has_navigation_intent = true;
    motion->has_movement_target = true;
    motion->movement_target_x = 0.0F;
    motion->movement_target_z = 40.0F;
    motion->speed = 2.2F;
  };
  auto stand = [&]() {
    movement->stop();
    MovementTestAccess::set_vx(*movement, 0.0F);
    MovementTestAccess::set_vz(*movement, 0.0F);
    motion->set_state(Engine::Core::MotionPresentationState::Idle);
    motion->has_navigation_intent = false;
    motion->has_movement_target = false;
    motion->speed = 0.0F;
  };

  auto request_for_time = [&](float animation_time) {
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.allow_template_cache = false;
    ctx.force_humanoid_lod = true;
    ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;
    ctx.animation_time = animation_time;
    ctx.entity = &entity;
    auto const anim = Render::GL::sample_anim_state(ctx);
    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(0U), prep);
    EXPECT_FALSE(prep.bodies.requests().empty());
    Render::GL::begin_humanoid_frame();
    return prep.bodies.requests().front();
  };

  constexpr float k_step = 1.0F / 60.0F;
  float time = 0.0F;
  walk();
  Render::Creature::CreatureRenderRequest settled{};
  for (int frame = 0; frame < 90; ++frame) {
    time += k_step;
    transform->position.z += 2.2F * k_step;
    settled = request_for_time(time);
  }
  ASSERT_EQ(settled.state, Render::Creature::AnimationStateId::Walk);
  EXPECT_FALSE(settled.full_body_blend.active())
      << "a settled walk is one clip, not a blend";

  stand();
  std::vector<float> stand_weights;
  std::vector<float> phases;

  for (int frame = 0; frame < 60; ++frame) {
    time += k_step;
    auto const request = request_for_time(time);
    if (request.full_body_blend.active() &&
        request.full_body_blend.state == Render::Creature::AnimationStateId::Walk) {
      stand_weights.push_back(1.0F - request.full_body_blend.weight);
      phases.push_back(request.full_body_blend.phase);
    } else if (request.full_body_blend.active()) {
      stand_weights.push_back(request.full_body_blend.weight);
      phases.push_back(request.phase);
    }
  }

  ASSERT_GE(stand_weights.size(), 8U) << "the stride vanished instead of blending out";
  EXPECT_LT(stand_weights.front(), 0.35F) << "the stand should not appear all at once";
  EXPECT_GT(stand_weights.back(), stand_weights.front())
      << "the stand should keep taking over";

  ASSERT_GE(phases.size(), 8U);
  EXPECT_NE(phases.front(), phases.back());
}

TEST(HumanoidPrepare, MultiSoldierCombatFallbackOffsetsAttackPhasePerSoldier) {
  class FixedSpecRenderer final : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::Pipeline::UnitVisualSpec spec)
        : Render::GL::HumanoidRendererBase(std::move(spec)) {}
  };

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const warm_renderer = registry.get("troops/roman/swordsman");
  ASSERT_TRUE(static_cast<bool>(warm_renderer));
  if (warm_renderer) {
    Render::GL::DrawContext warm_ctx{};
    warm_ctx.allow_template_cache = false;
    Engine::Core::StandaloneEntity warm_entity_scratch(996);
    Engine::Core::Entity& warm_entity = warm_entity_scratch.entity();
    auto* warm_unit =
        warm_entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    ASSERT_NE(warm_unit, nullptr);
    warm_unit->spawn_type = Game::Units::SpawnType::Swordsman;
    warm_unit->nation_id = Game::Systems::NationID::RomanRepublic;
    warm_ctx.entity = &warm_entity;
    CountingSubmitter warm_sink;
    warm_renderer(warm_ctx, warm_sink);
  }

  auto const archetype_id = find_archetype_id("troops/roman/swordsman");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "troops/roman/swordsman";
  spec.archetype_id = archetype_id;
  spec.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;
  FixedSpecRenderer const owner(spec);

  Engine::Core::StandaloneEntity entity_scratch(2);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->render_individuals_per_unit_override = 15;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;
  ctx.animation_time = 0.35F;
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.time = ctx.animation_time;
  anim.is_attacking = true;
  anim.is_melee = true;
  anim.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.attack_variant = 1U;
  anim.attack_offset = 0.20F;
  anim.has_attack_offset = true;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  ASSERT_GE(prep.bodies.requests().size(), 15U);

  std::vector<float> phases;
  std::unordered_set<Render::Creature::AnimationStateId> states;
  phases.reserve(prep.bodies.requests().size());
  for (const auto& req : prep.bodies.requests()) {
    states.insert(req.state);
    if (req.state == Render::Creature::AnimationStateId::AttackSword) {
      phases.push_back(req.phase);
    }
  }

  EXPECT_EQ(states.size(), 1U);
  EXPECT_EQ(states.count(Render::Creature::AnimationStateId::AttackSword), 1U);

  ASSERT_GE(phases.size(), 2U);
  std::size_t distinct_phase_count = 0U;
  std::vector<float> unique_phases;
  for (float const phase : phases) {
    bool duplicate = false;
    for (float const unique_phase : unique_phases) {
      if (std::abs(phase - unique_phase) <= 1.0e-5F) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) {
      unique_phases.push_back(phase);
      ++distinct_phase_count;
    }
  }

  EXPECT_GT(distinct_phase_count, 1U);
  EXPECT_TRUE(std::any_of(phases.begin(), phases.end(), [](float phase) {
    return std::abs(phase) > 1.0e-5F;
  }));
  auto const [min_phase, max_phase] = std::minmax_element(phases.begin(), phases.end());
  ASSERT_NE(min_phase, phases.end());
  ASSERT_NE(max_phase, phases.end());
  float const spread = *max_phase - *min_phase;

  EXPECT_GT(spread, 0.20F);
  EXPECT_LT(spread, 0.36F);
}

TEST(HumanoidPrepare, BuiltInBuildersSubmitRiggedGeometry) {
  EXPECT_GT(render_builder_submission_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic, false),
            0);
  EXPECT_GT(render_builder_submission_count(
                "troops/carthage/builder", Game::Systems::NationID::Carthage, false),
            0);
}

TEST(HumanoidPrepare, BuiltInCiviliansSubmitRiggedGeometry) {
  EXPECT_GT(render_civilian_submission_count("troops/roman/civilian",
                                             Game::Systems::NationID::RomanRepublic),
            0);
  EXPECT_GT(render_civilian_submission_count("troops/carthage/civilian",
                                             Game::Systems::NationID::Carthage),
            0);
}

TEST(HumanoidPrepare, UnarmedSupportArchetypesRouteMeleeToDedicatedBpatClips) {
  EXPECT_GT(render_builder_submission_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic, false),
            0);
  EXPECT_GT(render_builder_submission_count(
                "troops/carthage/builder", Game::Systems::NationID::Carthage, false),
            0);
  EXPECT_GT(render_civilian_submission_count("troops/roman/civilian",
                                             Game::Systems::NationID::RomanRepublic),
            0);
  EXPECT_GT(render_civilian_submission_count("troops/carthage/civilian",
                                             Game::Systems::NationID::Carthage),
            0);
  (void)render_runtime_mesh_count("troops/roman/healer",
                                  Game::Units::SpawnType::Healer,
                                  Game::Systems::NationID::RomanRepublic,
                                  false);
  (void)render_runtime_mesh_count("troops/carthage/healer",
                                  Game::Units::SpawnType::Healer,
                                  Game::Systems::NationID::Carthage,
                                  false);

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  constexpr std::array<std::string_view, 6> k_unarmed_roles{{
      "troops/roman/builder",
      "troops/carthage/builder",
      "troops/roman/civilian",
      "troops/carthage/civilian",
      "troops/roman/healer",
      "troops/carthage/healer",
  }};
  for (auto const role : k_unarmed_roles) {
    auto const archetype = find_archetype_id(role);
    ASSERT_NE(archetype, Render::Creature::k_invalid_archetype) << role;
    EXPECT_EQ(registry.clip_variant_count(
                  archetype, Render::Creature::AnimationStateId::AttackMelee),
              Animation::k_humanoid_unarmed_variant_count)
        << role;
    EXPECT_EQ(registry.resolve_bpat_clip(
                  archetype, Render::Creature::AnimationStateId::AttackMelee, 0U),
              Animation::k_humanoid_unarmed_jab_clip)
        << role;
    EXPECT_EQ(registry.resolve_bpat_clip(
                  archetype, Render::Creature::AnimationStateId::AttackMelee, 1U),
              Animation::k_humanoid_unarmed_cross_clip)
        << role;
    EXPECT_EQ(registry.resolve_bpat_clip(
                  archetype, Render::Creature::AnimationStateId::AttackMelee, 2U),
              Animation::k_humanoid_unarmed_hook_clip)
        << role;
  }

  auto const armed_healer = find_archetype_id("troops/carthage/healer");
  auto const unarmed_healer = find_archetype_id("troops/carthage/healer/unarmed");
  ASSERT_NE(armed_healer, Render::Creature::k_invalid_archetype);
  ASSERT_NE(unarmed_healer, Render::Creature::k_invalid_archetype);
  auto const* armed_desc = registry.get(armed_healer);
  auto const* unarmed_desc = registry.get(unarmed_healer);
  ASSERT_NE(armed_desc, nullptr);
  ASSERT_NE(unarmed_desc, nullptr);
  EXPECT_EQ(armed_desc->bake_attachment_count, unarmed_desc->bake_attachment_count + 1U)
      << "the Carthaginian healer must put the stave away for bare-hand combat";
}

TEST(HumanoidPrepare, BuiltInBuildersSubmitRiggedGeometryWhileConstructing) {
  EXPECT_GT(render_builder_submission_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic, true),
            0);
  EXPECT_GT(render_builder_submission_count(
                "troops/carthage/builder", Game::Systems::NationID::Carthage, true),
            0);
}

TEST(HumanoidPrepare, BuiltInBuildersVisibleIdleGeometryTouchesTerrain) {
  EXPECT_NEAR(render_builder_min_world_y(
                  "troops/roman/builder", Game::Systems::NationID::RomanRepublic, 2.4F),
              2.4F,
              0.25F);
  EXPECT_NEAR(render_builder_min_world_y(
                  "troops/carthage/builder", Game::Systems::NationID::Carthage, 2.4F),
              2.4F,
              0.25F);
}

TEST(HumanoidPrepare, BuilderConstructionFormationFacesInward) {
  auto const layout =
      Game::Formation::UnitLayoutLibrary::instance().resolve("rome", "work_party");
  ASSERT_NE(layout, Game::Formation::k_invalid_layout);

  float const spacing = 2.0F;
  constexpr int total = 8;
  for (int idx = 0; idx < total; ++idx) {
    Game::Formation::UnitLayoutQuery query;
    query.layout = layout;
    query.index = idx;
    query.row = 0;
    query.col = idx;
    query.rows = 1;
    query.cols = total;
    query.spacing = spacing;
    query.seed = 0x12345678U;
    auto const offset = Game::Formation::UnitLayoutSystem::instance().offset(query);
    float const yaw_rad = offset.yaw_offset * (std::numbers::pi_v<float> / 180.0F);
    float const world_x = offset.offset_x;
    float const world_z = offset.offset_z;

    float const face_x = std::sin(yaw_rad);
    float const face_z = std::cos(yaw_rad);

    float const world_r = std::sqrt(world_x * world_x + world_z * world_z);
    ASSERT_GT(world_r, 0.001F);
    float const inward_x = -world_x / world_r;
    float const inward_z = -world_z / world_r;
    EXPECT_NEAR(face_x, inward_x, 0.01F) << "idx=" << idx;
    EXPECT_NEAR(face_z, inward_z, 0.01F) << "idx=" << idx;
  }
}

TEST(HumanoidPrepare,
     RenderedSoldierRootsMatchRingsDuringTurnsCompressionAndIdleCorrections) {
  Render::GL::HumanoidRendererBase const owner;
  for (float const fps : {30.0F, 60.0F, 144.0F}) {
    SCOPED_TRACE(fps);
    Engine::Core::StandaloneEntity scratch(4344);
    auto& entity = scratch.entity();
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 2.0F);
    unit->spawn_type = Game::Units::SpawnType::Spearman;
    unit->nation_id = Game::Systems::NationID::RomanRepublic;
    unit->render_individuals_per_unit_override = 3;
    auto* transform = entity.add_component<Engine::Core::TransformComponent>();
    transform->scale = {0.55F, 0.55F, 0.55F};
    auto* shared = entity.add_component<Engine::Core::FormationPresentationComponent>();
    shared->rows = 1;
    shared->cols = 3;
    shared->soldiers.resize(3);
    for (std::uint16_t index = 0; index < 3; ++index) {
      shared->soldiers[index].slot_index = index;
      shared->soldiers[index].col = index;
      shared->soldiers[index].alive = true;
    }
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.entity = &entity;
    ctx.allow_template_cache = false;
    float previous_idle_yaw = 0.0F;
    for (std::uint32_t frame = 0; frame < 90; ++frame) {
      bool const idle = frame >= 30;
      transform->rotation.y = idle ? 30.0F : static_cast<float>(frame);
      transform->position = {
          2.0F, 0.0F, idle ? 1.0F : static_cast<float>(frame) / 30.0F};
      for (std::size_t index = 0; index < shared->soldiers.size(); ++index) {
        shared->soldiers[index].local_x =
            (static_cast<float>(index) - 1.0F) *
            (idle ? 0.82F : 1.0F - 0.18F * static_cast<float>(frame) / 30.0F);
        shared->soldiers[index].local_z =
            idle ? (frame % 2 == 0 ? -0.01F : 0.01F) : 0.0F;
      }
      Render::GL::AnimationInputs anim{};
      anim.time = static_cast<float>(frame) / fps;
      anim.movement_state = idle ? Render::Creature::MovementAnimationState::Idle
                                 : Render::Creature::MovementAnimationState::Walk;
      Render::Humanoid::HumanoidPreparation prep;
      Render::Humanoid::prepare_humanoid_instances(
          owner, ctx, anim, test_runtime(frame), prep);
      auto const bodies = prep.bodies.requests();
      auto const root = Render::Entity::resolve_formation_root(&entity, *transform);
      auto const rings =
          Render::GL::build_selection_ring_layout({.soldiers = shared->soldiers,
                                                   .position = root.position,
                                                   .yaw_degrees = root.yaw});
      ASSERT_EQ(bodies.size(), rings.size());
      ASSERT_EQ(bodies.size(), 3U);
      for (std::size_t index = 0; index < bodies.size(); ++index) {
        auto const origin = bodies[index].world.map(QVector3D());
        EXPECT_NEAR(origin.x(), rings[index].world_x, 1e-5F);
        EXPECT_NEAR(origin.z(), rings[index].world_z, 1e-5F);
      }
      auto const forward = bodies.front().world.mapVector(QVector3D(0.0F, 0.0F, 1.0F));
      float const yaw = std::atan2(forward.x(), forward.z());
      if (frame > 60) {
        EXPECT_NEAR(yaw, previous_idle_yaw, 1e-5F);
      }
      previous_idle_yaw = yaw;
    }
  }
}

TEST(HumanoidPrepare, ActiveBuilderWorkOverridesSharedTravellingRowsWithCircle) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(4242);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 2.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->render_individuals_per_unit_override = 4;
  entity.add_component<Engine::Core::TransformComponent>();
  auto* shared = entity.add_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(shared, nullptr);
  shared->rows = 2;
  shared->cols = 2;
  for (std::uint16_t index = 0; index < 4U; ++index) {
    shared->soldiers.push_back({.slot_index = index,
                                .row = static_cast<std::uint16_t>(index / 2U),
                                .col = static_cast<std::uint16_t>(index % 2U),
                                .local_x = 20.0F + static_cast<float>(index),
                                .local_z = 30.0F,
                                .alive = true});
  }
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.is_constructing = true;
  anim.construction_progress = 0.5F;
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto const* cache =
      entity.get_component<Render::Humanoid::HumanoidInstanceStateComponent>();
  ASSERT_NE(cache, nullptr);
  ASSERT_EQ(cache->layout.instances.size(), 4U);
  EXPECT_EQ(
      cache->layout.unit_layout,
      Game::Formation::UnitLayoutLibrary::instance().resolve("rome", "work_party"));
  for (auto const& soldier : cache->layout.instances) {
    EXPECT_LT(std::abs(soldier.offset_x), 10.0F);
    EXPECT_LT(std::abs(soldier.offset_z), 10.0F);
    EXPECT_GT(std::hypot(soldier.offset_x, soldier.offset_z), 1.0F);
  }
}

TEST(HumanoidPrepare, ConstructingBuilderRingsFollowTheWorkCircleBodies) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(4245);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 2.0F);
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->render_individuals_per_unit_override = 4;
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  transform->position = {5.0F, 0.0F, -3.0F};
  transform->rotation.y = 40.0F;
  auto* shared = entity.add_component<Engine::Core::FormationPresentationComponent>();
  shared->rows = 2;
  shared->cols = 2;
  for (std::uint16_t index = 0; index < 4U; ++index) {
    shared->soldiers.push_back({.slot_index = index,
                                .row = static_cast<std::uint16_t>(index / 2U),
                                .col = static_cast<std::uint16_t>(index % 2U),
                                .local_x = 20.0F + static_cast<float>(index),
                                .local_z = 30.0F,
                                .alive = true});
  }
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.is_constructing = true;
  anim.construction_progress = 0.5F;
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto const* cache =
      entity.get_component<Render::Humanoid::HumanoidInstanceStateComponent>();
  ASSERT_NE(cache, nullptr);
  auto const root = Render::Entity::resolve_formation_root(&entity, *transform);
  auto const shared_rings =
      Render::GL::build_selection_ring_layout({.soldiers = shared->soldiers,
                                               .position = root.position,
                                               .yaw_degrees = root.yaw});
  auto const rings = Render::GL::build_selection_ring_layout(
      {.soldiers = shared->soldiers,
       .position = root.position,
       .yaw_degrees = root.yaw,
       .body_slots = Render::GL::selection_ring_body_slots(
           true, &cache->layout, shared->soldiers.size())});
  auto const bodies = prep.bodies.requests();
  ASSERT_EQ(bodies.size(), 4U);
  ASSERT_EQ(rings.size(), bodies.size());
  ASSERT_EQ(shared_rings.size(), bodies.size());
  for (std::size_t index = 0; index < bodies.size(); ++index) {
    auto const origin = bodies[index].world.map(QVector3D());
    EXPECT_NEAR(origin.x(), rings[index].world_x, 1e-4F) << "idx=" << index;
    EXPECT_NEAR(origin.z(), rings[index].world_z, 1e-4F) << "idx=" << index;
    EXPECT_GT(std::hypot(origin.x() - shared_rings[index].world_x,
                         origin.z() - shared_rings[index].world_z),
              10.0F)
        << "idx=" << index;
  }

  EXPECT_TRUE(Render::GL::selection_ring_body_slots(
                  false, &cache->layout, shared->soldiers.size())
                  .empty());
}

TEST(HumanoidPrepare, FormationGuardDoesNotInheritTheStrikeCarriersAuthoredClip) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;
  Engine::Core::StandaloneEntity scratch(4343);
  auto& entity = scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 2.0F);
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  unit->render_individuals_per_unit_override = 2;
  entity.add_component<Engine::Core::TransformComponent>();
  auto* shared = entity.add_component<Engine::Core::FormationPresentationComponent>();
  shared->rows = 1;
  shared->cols = 2;
  shared->melee_ordered = true;
  shared->target_alive = true;
  shared->target_id = 99;
  for (std::uint16_t index = 0; index < 2; ++index) {
    Engine::Core::FormationSoldierPresentation soldier;
    soldier.slot_index = index;
    soldier.col = index;
    soldier.local_x = static_cast<float>(index);
    soldier.alive = true;
    soldier.opponent_id = 99;
    soldier.damage_carrier = index == 1;
    soldier.target_held_seconds = 0.3F;
    soldier.combat_role = index == 0
                              ? Engine::Core::FormationSoldierCombatRole::Guard
                              : Engine::Core::FormationSoldierCombatRole::LeadStrike;
    soldier.action = index == 0 ? Engine::Core::FormationSoldierAction::MeleeGuard
                                : Engine::Core::FormationSoldierAction::MeleeEngaged;
    shared->soldiers.push_back(soldier);
  }
  ctx.entity = &entity;
  Render::GL::AnimationInputs anim{};
  anim.time = 2.0F;
  anim.is_melee = true;
  anim.is_attacking = true;
  anim.is_in_melee_lock = true;
  anim.attack_family = Engine::Core::CombatAttackFamily::Spear;
  anim.has_authored_action_phase = true;
  anim.authored_action_phase = 0.82F;
  anim.has_authored_action_clip = true;
  anim.authored_action_clip = Animation::k_humanoid_attack_spear_a_clip;
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  auto const requests = prep.bodies.requests();
  ASSERT_EQ(requests.size(), 2U);
  EXPECT_NE(requests[0].clip_id, anim.authored_action_clip);
  EXPECT_EQ(requests[1].clip_id, anim.authored_action_clip);
  EXPECT_NEAR(requests[1].phase, anim.authored_action_phase, 1.0e-4F);
  EXPECT_EQ(requests[1].upper_body_overlay.clip_id, Animation::k_unmapped_clip);

  // The snapshot keeps the previous gesture during recovery and until the
  // next beat. A soldier taking over the slot should wait in guard.
  shared = entity.get_component<Engine::Core::FormationPresentationComponent>();
  ASSERT_NE(shared, nullptr);
  auto& next = shared->soldiers[0];
  auto& prior = shared->soldiers[1];
  std::swap(next.damage_carrier, prior.damage_carrier);
  std::swap(next.action, prior.action);
  std::swap(next.combat_role, prior.combat_role);
  anim.has_authored_action_clip = false;
  anim.has_authored_action_phase = false;
  auto expect_guard = [&](Render::GL::CombatAnimPhase phase, float progress) {
    anim.time += 0.05F;
    anim.combat_phase = phase;
    anim.combat_phase_progress = progress;
    Render::Humanoid::HumanoidPreparation waiting;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(0U), waiting);
    auto const after = waiting.bodies.requests();
    ASSERT_EQ(after.size(), 2U);
    EXPECT_EQ(after[0].clip_id, Animation::k_humanoid_hold_clip);
  };
  expect_guard(Render::GL::CombatAnimPhase::Recover, 0.88F);
  expect_guard(Render::GL::CombatAnimPhase::Reposition, 0.25F);
  anim.is_attacking = false;
  expect_guard(Render::GL::CombatAnimPhase::Reposition, 1.0F);
}

TEST(HumanoidPrepare, BuilderConstructionPlaybackUsesWorkClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;
  using Render::Creature::Pipeline::humanoid_clip_variant_for_anim;

  EXPECT_GT(render_builder_submission_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic, true),
            0);

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const builder_id = find_archetype_id("troops/roman/builder");
  ASSERT_NE(builder_id, Render::Creature::k_invalid_archetype);

  Render::GL::HumanoidAnimationContext construct_anim{};
  construct_anim.inputs.is_constructing = true;
  construct_anim.inputs.construction_progress = 0.35F;
  construct_anim.jitter_seed = 0.11F;

  auto const playback = humanoid_bpat_playback_for_anim(
      builder_id, Render::Creature::Bpat::k_species_humanoid, construct_anim);
  ASSERT_TRUE(playback.has_value());
  EXPECT_EQ(playback->clip_id,
            registry.resolve_bpat_clip(
                builder_id,
                AnimationStateId::AttackSword,
                humanoid_clip_variant_for_anim(builder_id, construct_anim)));
  EXPECT_NE(playback->clip_id, registry.bpat_clip(builder_id, AnimationStateId::Idle));
}

TEST(AnimationCoreClipVariantManifest, RenderClipVariantUsesAnimationCorePolicy) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::humanoid_clip_variant_for_state;

  auto const archetype = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext attack_anim{};
  attack_anim.inputs.attack_variant = 2U;
  EXPECT_EQ(
      humanoid_clip_variant_for_state(
          archetype, attack_anim, AnimationStateId::AttackSword),
      Animation::resolve_humanoid_clip_variant({
          .state = Animation::StateId::AttackSword,
          .attack_variant = 2U,
          .available_variant_count = Animation::k_humanoid_attack_sword_variant_count,
      }));

  Render::GL::HumanoidAnimationContext construction_anim{};
  construction_anim.inputs.is_constructing = true;
  construction_anim.construction_role = Render::GL::ConstructionRole::Saw;
  EXPECT_EQ(
      humanoid_clip_variant_for_state(
          archetype, construction_anim, AnimationStateId::AttackSword),
      Animation::resolve_humanoid_clip_variant({
          .state = Animation::StateId::AttackSword,
          .is_constructing = true,
          .construction_role = Animation::HumanoidConstructionRole::Saw,
          .available_variant_count = Animation::k_humanoid_attack_sword_variant_count,
      }));

  Render::GL::HumanoidAnimationContext idle_anim{};
  idle_anim.ambient_idle_type = Render::GL::AmbientIdleType::PlantFlag;
  EXPECT_EQ(
      humanoid_clip_variant_for_state(archetype, idle_anim, AnimationStateId::Idle),
      Animation::resolve_humanoid_clip_variant({
          .state = Animation::StateId::Idle,
          .ambient_idle = Animation::HumanoidAmbientIdle::PlantFlag,
          .available_variant_count = Animation::k_humanoid_idle_variant_count,
      }));
}

TEST(AnimationCoreClipVariantManifest,
     ConstructionRoleSelectionUsesAnimationCorePolicy) {
  using Animation::HumanoidConstructionRole;

  EXPECT_EQ(Animation::humanoid_construction_role_for_variant_index(0U),
            HumanoidConstructionRole::Hammer);
  EXPECT_EQ(Animation::humanoid_construction_role_for_variant_index(1U),
            HumanoidConstructionRole::Saw);
  EXPECT_EQ(Animation::humanoid_construction_role_for_variant_index(2U),
            HumanoidConstructionRole::Chisel);
  EXPECT_EQ(Animation::humanoid_construction_role_for_variant_index(3U),
            HumanoidConstructionRole::KneelingChisel);
  EXPECT_EQ(Animation::humanoid_construction_role_for_variant_index(4U),
            HumanoidConstructionRole::Hammer);

  EXPECT_EQ(Animation::resolve_humanoid_construction_role({
                .seed = 123U,
                .force_single_soldier = true,
                .variant_table_can_select_roles = true,
                .variant_stride = 4U,
                .variant_is_seed_based = true,
            }),
            HumanoidConstructionRole::Hammer);
  EXPECT_EQ(Animation::resolve_humanoid_construction_role({
                .seed = 123U,
                .variant_table_can_select_roles = false,
                .variant_stride = 4U,
                .variant_is_seed_based = true,
            }),
            HumanoidConstructionRole::Hammer);

  for (std::uint8_t variant_index = 0U; variant_index < 4U; ++variant_index) {
    auto const expected =
        Animation::humanoid_construction_role_for_variant_index(variant_index);
    bool found_seed = false;
    for (std::uint32_t seed = 0U; seed < 1024U && !found_seed; ++seed) {
      found_seed = Animation::resolve_humanoid_construction_role({
                       .seed = seed,
                       .variant_table_can_select_roles = true,
                       .variant_stride = 4U,
                       .variant_is_seed_based = true,
                   }) == expected;
    }
    EXPECT_TRUE(found_seed) << "variant_index=" << unsigned(variant_index);
  }
}

TEST(AnimationCorePlaybackManifest, RenderHoldAndGuardUseAnimationCorePolicy) {
  Render::GL::AnimationInputs hold_inputs{};
  hold_inputs.is_in_hold_mode = true;
  hold_inputs.hold_entry_progress = 0.5F;
  EXPECT_FLOAT_EQ(Render::GL::hold_transition_amount(hold_inputs),
                  Animation::humanoid_hold_transition_amount({
                      .is_in_hold_mode = true,
                      .hold_entry_progress = 0.5F,
                  }));

  Render::GL::AnimationInputs guard_inputs{};
  guard_inputs.is_guarding = true;
  guard_inputs.guard_pose_progress = 0.25F;
  EXPECT_FLOAT_EQ(Render::GL::guard_pose_amount(guard_inputs),
                  Animation::humanoid_guard_pose_amount({
                      .is_guarding = true,
                      .guard_pose_progress = 0.25F,
                  }));
}

TEST(AnimationCorePlaybackManifest, RenderPlaybackPhaseUsesAnimationCorePolicy) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::MovementAnimationState;
  using Render::Creature::Pipeline::humanoid_phase_for_state;

  Render::GL::HumanoidAnimationContext anim{};

  anim.inputs.death_progress = 1.3F;
  EXPECT_FLOAT_EQ(humanoid_phase_for_state(anim, AnimationStateId::Die),
                  Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::Die,
                      .death_progress = 1.3F,
                  }));

  anim = {};
  anim.inputs.is_in_hold_mode = true;
  anim.inputs.hold_entry_progress = 0.5F;
  EXPECT_FLOAT_EQ(humanoid_phase_for_state(anim, AnimationStateId::Hold),
                  Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::Hold,
                      .is_in_hold_mode = true,
                      .hold_entry_progress = 0.5F,
                  }));

  anim = {};
  anim.inputs.is_constructing = true;
  anim.inputs.construction_progress = 0.8F;
  anim.jitter_seed = 0.45F;
  EXPECT_NEAR(humanoid_phase_for_state(anim, AnimationStateId::AttackSword),
              Animation::resolve_humanoid_playback_phase({
                  .state = Animation::StateId::AttackSword,
                  .is_constructing = true,
                  .construction_progress = 0.8F,
                  .construction_jitter_seed = 0.45F,
              }),
              1.0e-6F);

  anim = {};
  anim.attack_phase = 0.61F;
  EXPECT_FLOAT_EQ(humanoid_phase_for_state(anim, AnimationStateId::AttackSpear),
                  Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::AttackSpear,
                      .attack_phase = 0.61F,
                  }));

  anim = {};
  anim.ambient_idle_type = Render::GL::AmbientIdleType::RaiseWeapon;
  anim.ambient_idle_phase = 0.37F;
  EXPECT_FLOAT_EQ(humanoid_phase_for_state(anim, AnimationStateId::Idle),
                  Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::Idle,
                      .ambient_idle = Animation::HumanoidAmbientIdle::RaiseWeapon,
                      .ambient_idle_phase = 0.37F,
                  }));

  anim = {};
  anim.inputs.is_mounted = true;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.movement_state = MovementAnimationState::Idle;
  anim.attack_phase = 0.5F;
  EXPECT_FLOAT_EQ(humanoid_phase_for_state(anim, AnimationStateId::RidingCharge),
                  Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::RidingCharge,
                      .is_mounted = true,
                      .is_attacking = true,
                      .is_melee = true,
                      .movement_state = Animation::MovementState::Idle,
                      .attack_phase = 0.5F,
                  }));

  anim = {};
  anim.gait.cycle_phase = 0.82F;
  EXPECT_FLOAT_EQ(humanoid_phase_for_state(anim, AnimationStateId::Walk),
                  Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::Walk,
                      .gait_cycle_phase = 0.82F,
                  }));
}

TEST(AnimationCorePlaybackManifest, SettledHoldUsesItsBreathingCycle) {
  EXPECT_FLOAT_EQ(Animation::resolve_humanoid_playback_phase({
                      .state = Animation::StateId::Hold,
                      .is_in_hold_mode = true,
                      .hold_entry_progress = 1.0F,
                      .gait_cycle_phase = 0.37F,
                  }),
                  0.37F);
}

TEST(AnimationCorePlaybackManifest, ConstructionPoseEasesInAndRetainsItsRole) {
  Animation::HumanoidConstructionTransitionState state{};
  auto sample = Animation::resolve_humanoid_construction_transition({
      .state = state,
      .constructing = false,
      .sample_time = 1.0F,
  });

  sample = Animation::resolve_humanoid_construction_transition({
      .state = sample.state,
      .constructing = true,
      .sample_time = 1.10F,
      .construction_phase = 0.42F,
      .role = Animation::HumanoidConstructionRole::Saw,
  });

  EXPECT_GT(sample.pose_weight, 0.0F);
  EXPECT_LT(sample.pose_weight, 1.0F);
  EXPECT_FLOAT_EQ(sample.phase, 0.42F);
  EXPECT_EQ(sample.role, Animation::HumanoidConstructionRole::Saw);
}

TEST(AnimationCorePlaybackManifest, ColdConstructionStateStartsInWorkPose) {
  auto const sample = Animation::resolve_humanoid_construction_transition({
      .constructing = true,
      .sample_time = 3.25F,
      .construction_phase = 0.42F,
      .role = Animation::HumanoidConstructionRole::Hammer,
  });

  EXPECT_FLOAT_EQ(sample.pose_weight, 1.0F);
  EXPECT_FLOAT_EQ(sample.phase, 0.42F);
  EXPECT_EQ(sample.role, Animation::HumanoidConstructionRole::Hammer);
}

TEST(AnimationCorePlaybackManifest, ConstructionPoseEasesOutFromTheLastWorkFrame) {
  Animation::HumanoidConstructionTransitionState state{};
  state.initialized = true;
  state.blend = 1.0F;
  state.last_sample_time = 2.0F;
  state.retained_phase = 0.68F;
  state.retained_role = Animation::HumanoidConstructionRole::Hammer;

  auto const sample = Animation::resolve_humanoid_construction_transition({
      .state = state,
      .constructing = false,
      .sample_time = 2.10F,
  });

  EXPECT_GT(sample.pose_weight, 0.0F);
  EXPECT_LT(sample.pose_weight, 1.0F);
  EXPECT_FLOAT_EQ(sample.phase, 0.68F);
  EXPECT_EQ(sample.role, Animation::HumanoidConstructionRole::Hammer);
}

TEST(AnimationCoreActionManifest, DeathActionSuppressesOtherActionFlags) {
  auto const sample = Animation::resolve_humanoid_action_sample({
      .death =
          {
              .active = true,
              .dying = true,
              .state_time = 0.5F,
              .state_duration = 2.0F,
              .variant = 3U,
          },
      .combat =
          {
              .has_state = true,
              .phase = Animation::CombatPhase::Strike,
              .attack_family = Animation::CombatAttackFamily::Sword,
          },
      .melee_lock = {.in_lock = true, .participates = true},
      .hit_reaction = {.active = true, .intensity = 1.0F},
  });

  EXPECT_TRUE(sample.is_dying);
  EXPECT_FALSE(sample.is_dead);
  EXPECT_FLOAT_EQ(sample.death_progress, 0.25F);
  EXPECT_EQ(sample.death_variant, 3U);
  EXPECT_FALSE(sample.is_attacking);
  EXPECT_FALSE(sample.is_hit_reacting);
  EXPECT_FALSE(sample.is_in_melee_lock);
}

TEST(AnimationCoreActionManifest, ConstructionProgressWrapsAuthoredCycle) {
  auto const sample = Animation::resolve_humanoid_action_sample({
      .construction =
          {
              .active = true,
              .build_time = 4.0F,
              .time_remaining = 2.5F,
              .cycles_per_second = 1.75F,
          },
  });

  EXPECT_TRUE(sample.is_constructing);
  EXPECT_NEAR(sample.construction_progress, 0.625F, 1.0e-6F);
}

TEST(AnimationCoreActionManifest, CombatStateSetsAttackPhaseAndFamily) {
  auto const sword = Animation::resolve_humanoid_action_sample({
      .combat =
          {
              .has_state = true,
              .phase = Animation::CombatPhase::Recover,
              .phase_time = 0.15F,
              .phase_duration = 0.30F,
              .attack_family = Animation::CombatAttackFamily::Sword,
              .attack_variant = 2U,
              .finisher_attack = true,
              .attack_offset = 0.4F,
          },
  });

  EXPECT_TRUE(sword.is_attacking);
  EXPECT_TRUE(sword.is_melee);
  EXPECT_TRUE(sword.attack_from_combat_state);
  EXPECT_EQ(sword.combat_phase, Animation::CombatPhase::Recover);
  EXPECT_FLOAT_EQ(sword.combat_phase_progress, 0.5F);
  EXPECT_EQ(sword.attack_family, Animation::CombatAttackFamily::Sword);
  EXPECT_EQ(sword.attack_variant, 2U);
  EXPECT_TRUE(sword.finisher_attack);
  EXPECT_TRUE(sword.has_attack_offset);

  auto const fallback = Animation::resolve_humanoid_action_sample({
      .combat =
          {
              .has_state = true,
              .phase = Animation::CombatPhase::Strike,
              .attack_family = Animation::CombatAttackFamily::None,
              .fallback_mode_is_melee = true,
          },
  });
  EXPECT_TRUE(fallback.is_melee);
}

TEST(AnimationCoreActionManifest, MeleeLockCreatesFallbackAttackOnlyWhenNeeded) {
  auto const sample = Animation::resolve_humanoid_action_sample({
      .melee_lock =
          {
              .in_lock = true,
              .participates = true,
              .fallback_attack_family = Animation::CombatAttackFamily::Spear,
          },
  });

  EXPECT_TRUE(sample.is_attacking);
  EXPECT_TRUE(sample.is_melee);
  EXPECT_TRUE(sample.is_in_melee_lock);
  EXPECT_TRUE(sample.attack_from_melee_lock);
  EXPECT_EQ(sample.attack_family, Animation::CombatAttackFamily::Spear);
}

TEST(AnimationCoreActionManifest, AuthoredCombatPhasePreservesPhysicalMeleeLock) {
  auto const sample = Animation::resolve_humanoid_action_sample({
      .combat =
          {
              .has_state = true,
              .phase = Animation::CombatPhase::Strike,
              .attack_family = Animation::CombatAttackFamily::Spear,
          },
      .melee_lock =
          {
              .in_lock = true,
              .participates = true,
              .fallback_attack_family = Animation::CombatAttackFamily::Spear,
          },
  });

  EXPECT_TRUE(sample.is_attacking);
  EXPECT_TRUE(sample.attack_from_combat_state);
  EXPECT_FALSE(sample.attack_from_melee_lock);
  EXPECT_TRUE(sample.is_in_melee_lock);
}

TEST(AnimationCoreActionManifest, AHitKeepsItsStrengthAndDirectionWhileItIsPlayed) {
  auto const sample = Animation::resolve_humanoid_action_sample({
      .hit_reaction =
          {
              .active = true,
              .reaction_time = 0.075F,
              .reaction_duration = 0.30F,
              .intensity = 2.0F,
              .direction_x = 0.6F,
              .direction_z = -0.8F,
              .twist = -0.4F,
          },
  });

  EXPECT_TRUE(sample.is_hit_reacting);
  EXPECT_FLOAT_EQ(sample.hit_reaction_progress, 0.25F);
  EXPECT_FLOAT_EQ(sample.hit_reaction_intensity, 2.0F);
  EXPECT_FLOAT_EQ(sample.hit_recoil_x, 0.6F);
  EXPECT_FLOAT_EQ(sample.hit_recoil_z, -0.8F);
  EXPECT_FLOAT_EQ(sample.hit_twist, -0.4F);
}

TEST(AnimationCoreActionManifest, ALongStaggerIsAsSuddenAsAShortOne) {
  using Kind = Animation::HitReactionKind;
  float const natural = Animation::hit_reaction_duration(Kind::Stagger);
  float const peak = Animation::impact_peak(Kind::Stagger);
  for (float const lasting : {natural, 1.0F, 1.6F}) {
    EXPECT_NEAR(Animation::reaction_phase(Kind::Stagger, peak * natural, lasting),
                peak,
                1.0e-5F);
    EXPECT_NEAR(
        Animation::reaction_phase(Kind::Stagger, lasting, lasting), 1.0F, 1.0e-5F);
    float previous = 0.0F;
    for (float seconds = 0.0F; seconds < lasting; seconds += 1.0F / 60.0F) {
      float const phase = Animation::reaction_phase(Kind::Stagger, seconds, lasting);
      EXPECT_GE(phase, previous);
      previous = phase;
    }
  }
}

TEST(AnimationCoreActionManifest, RangedProjectileAttackCanBecomeCast) {
  auto const fireball = Animation::resolve_humanoid_action_sample({
      .combat =
          {
              .has_state = true,
              .phase = Animation::CombatPhase::Strike,
              .attack_family = Animation::CombatAttackFamily::Bow,
          },
      .cast =
          {
              .has_projectile_cast = true,
              .kind = Animation::CastVisualKind::Fireball,
          },
  });

  EXPECT_TRUE(fireball.is_attacking);
  EXPECT_FALSE(fireball.is_melee);
  EXPECT_TRUE(fireball.is_casting);
  EXPECT_EQ(fireball.cast_kind, Animation::CastVisualKind::Fireball);

  auto const melee = Animation::resolve_humanoid_action_sample({
      .combat =
          {
              .has_state = true,
              .phase = Animation::CombatPhase::Strike,
              .attack_family = Animation::CombatAttackFamily::Sword,
          },
      .cast = {.has_projectile_cast = true,
               .kind = Animation::CastVisualKind::Fireball},
  });
  EXPECT_FALSE(melee.is_casting);
}

TEST(AnimationCoreActionManifest, CommanderFlagRallyPoseOwnsPlantPhase) {
  auto inactive = Animation::resolve_humanoid_commander_flag_rally_pose({
      .has_commander = true,
      .planting = false,
      .animation_timer = 0.5F,
      .cost = 1.0F,
  });
  EXPECT_FALSE(inactive.active);
  EXPECT_FLOAT_EQ(inactive.phase, 0.0F);

  auto const free = Animation::resolve_humanoid_commander_flag_rally_pose({
      .has_commander = true,
      .planting = true,
      .animation_timer = 9.0F,
      .cost = 0.0F,
  });
  EXPECT_TRUE(free.active);
  EXPECT_FLOAT_EQ(free.phase, 1.0F);

  auto const clamped = Animation::resolve_humanoid_commander_flag_rally_pose({
      .has_commander = true,
      .planting = true,
      .animation_timer = 0.25F,
      .cost = 1.0F,
  });
  EXPECT_TRUE(clamped.active);
  EXPECT_FLOAT_EQ(clamped.phase, 0.75F);
}

TEST(AnimationCoreActionManifest, ApproximateAttackPhaseUsesIdleWrapOrPhaseWindow) {
  EXPECT_NEAR(Animation::approximate_humanoid_attack_phase({
                  .is_attacking = true,
                  .combat_phase = Animation::CombatPhase::Idle,
                  .sample_time = 1.75F,
                  .attack_offset = 0.5F,
                  .has_attack_offset = true,
              }),
              0.25F,
              1.0e-6F);

  auto const window =
      Animation::attack_phase_window(Animation::CombatPhase::Strike, false, true);
  EXPECT_NEAR(Animation::approximate_humanoid_attack_phase({
                  .is_attacking = true,
                  .combat_phase = Animation::CombatPhase::Strike,
                  .combat_phase_progress = 0.25F,
                  .finisher_attack = true,
              }),
              window.start + (window.end - window.start) * 0.25F,
              1.0e-6F);
}

TEST(AnimationCoreMicroVariationManifest,
     DisabledWithoutAuthoritativeMultiSoldierCombat) {
  Animation::HumanoidCombatMicroVariationInputs inputs{};
  inputs.lane = Animation::SoldierCombatLane::LeadStrike;
  inputs.combat_phase = Animation::CombatPhase::Impact;
  inputs.is_attacking = true;
  inputs.attack_phase = 0.55F;
  inputs.sample_time = 1.0F;

  auto disabled = Animation::resolve_humanoid_combat_micro_variation(inputs);
  EXPECT_FALSE(disabled.active);
  EXPECT_FLOAT_EQ(disabled.torso_lean, 0.0F);
  EXPECT_FLOAT_EQ(disabled.impact_stagger, 0.0F);

  inputs.multi_soldier_unit = true;
  disabled = Animation::resolve_humanoid_combat_micro_variation(inputs);
  EXPECT_FALSE(disabled.active);

  inputs.authoritative_combat = true;
  inputs.is_dying = true;
  disabled = Animation::resolve_humanoid_combat_micro_variation(inputs);
  EXPECT_FALSE(disabled.active);

  inputs.is_dying = false;
  inputs.is_dead = true;
  disabled = Animation::resolve_humanoid_combat_micro_variation(inputs);
  EXPECT_FALSE(disabled.active);
}

TEST(AnimationCoreMicroVariationManifest,
     LeadStrikeUsesAttackPressureAndImpactStagger) {
  auto const variation = Animation::resolve_humanoid_combat_micro_variation({
      .multi_soldier_unit = true,
      .authoritative_combat = true,
      .lane = Animation::SoldierCombatLane::LeadStrike,
      .combat_phase = Animation::CombatPhase::Strike,
      .is_attacking = true,
      .attack_phase = 0.55F,
      .sample_time = 1.0F,
      .inst_seed = 0U,
  });

  EXPECT_TRUE(variation.active);
  EXPECT_FLOAT_EQ(variation.lane_sign, -1.0F);
  EXPECT_NEAR(variation.breath, std::sin(5.3F) * 0.004F, 1.0e-6F);
  EXPECT_FLOAT_EQ(variation.torso_lean, 0.030F);
  EXPECT_FLOAT_EQ(variation.shoulder_delay, 0.018F);
  EXPECT_FLOAT_EQ(variation.wrist_angle, 0.014F);
  EXPECT_FLOAT_EQ(variation.foot_adjust, 0.022F);
  EXPECT_FLOAT_EQ(variation.head_tracking, 0.010F);
  EXPECT_FLOAT_EQ(variation.impact_stagger, 0.016F);
}

TEST(AnimationCoreMicroVariationManifest, ShieldBraceUsesLaneSignAndShieldReaction) {
  auto const variation = Animation::resolve_humanoid_combat_micro_variation({
      .multi_soldier_unit = true,
      .authoritative_combat = true,
      .lane = Animation::SoldierCombatLane::ShieldBrace,
      .combat_phase = Animation::CombatPhase::Idle,
      .is_attacking = false,
      .attack_phase = 0.25F,
      .sample_time = 1.0F,
      .inst_seed = 0U,
  });

  EXPECT_TRUE(variation.active);
  EXPECT_FLOAT_EQ(variation.lane_sign, -1.0F);
  EXPECT_FLOAT_EQ(variation.lateral_tilt, 0.018F);
  EXPECT_FLOAT_EQ(variation.shield_reaction, 0.020F);
  EXPECT_FLOAT_EQ(variation.foot_adjust, -0.010F);
  EXPECT_FLOAT_EQ(variation.head_tracking, -0.006F);
  EXPECT_FLOAT_EQ(variation.impact_stagger, 0.0F);
}

TEST(AnimationCoreMicroVariationManifest, RangedReloadOffsetsReloadSide) {
  auto const variation = Animation::resolve_humanoid_combat_micro_variation({
      .multi_soldier_unit = true,
      .authoritative_combat = true,
      .lane = Animation::SoldierCombatLane::RangedReload,
      .combat_phase = Animation::CombatPhase::Recover,
      .is_attacking = false,
      .attack_phase = 0.25F,
      .sample_time = 1.0F,
      .inst_seed = 128U,
  });

  EXPECT_TRUE(variation.active);
  EXPECT_FLOAT_EQ(variation.lane_sign, 1.0F);
  EXPECT_FLOAT_EQ(variation.torso_lean, -0.014F);
  EXPECT_FLOAT_EQ(variation.shoulder_delay, -0.012F);
  EXPECT_FLOAT_EQ(variation.wrist_angle, -0.010F);
  EXPECT_FLOAT_EQ(variation.foot_adjust, -0.012F);
}

TEST(AnimationCoreGuardManifest, ShieldlessAndUnknownFamiliesResolveNone) {
  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose({
                .has_left_hand_shield = false,
                .shield_family = Animation::GuardShieldFamily::Roman,
            }),
            Animation::ShieldFormationPose::None);

  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose({
                .has_left_hand_shield = true,
                .shield_family = Animation::GuardShieldFamily::None,
            }),
            Animation::ShieldFormationPose::None);
}

TEST(AnimationCoreGuardManifest, RomanInteriorFormationUsesTopShield) {
  auto const pose = Animation::resolve_humanoid_guard_shield_pose({
      .has_left_hand_shield = true,
      .infantry_formation_unit = true,
      .formation_active = true,
      .defensive_layout_raised = true,
      .shield_family = Animation::GuardShieldFamily::Roman,
      .row = 1,
      .col = 1,
      .rows = 3,
      .cols = 3,
  });

  EXPECT_EQ(pose, Animation::ShieldFormationPose::RomanTop);
}

TEST(AnimationCoreGuardManifest, TheShieldRoofBelongsToTheShellNotToTheGuardOrder) {
  auto const inputs_for = [](bool guarding, bool raised) {
    return Animation::HumanoidGuardShieldPoseInputs{
        .has_left_hand_shield = true,
        .infantry_formation_unit = true,
        .formation_active = guarding,
        .guard_mode_active = guarding,
        .defensive_layout_raised = raised,
        .shield_family = Animation::GuardShieldFamily::Roman,
        .row = 1,
        .col = 1,
        .rows = 3,
        .cols = 3,
    };
  };

  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose(inputs_for(true, false)),
            Animation::ShieldFormationPose::RomanFront)
      << "guard mode alone must not raise shields overhead";
  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose(inputs_for(true, true)),
            Animation::ShieldFormationPose::RomanTop);
  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose(inputs_for(false, true)),
            Animation::ShieldFormationPose::RomanTop)
      << "a man keeps his place in the roof while the shell comes down, after the "
         "guard order that raised it has ended; dropping to the front pose there "
         "snapped every roof shield in one frame";
}

TEST(AnimationCoreGuardManifest, TheShellGoesUpFromTheFrontRankBack) {
  using Animation::formation_shell_rank_amount;
  constexpr int k_rows = 4;
  constexpr int k_front = k_rows - 1;
  constexpr int k_rear = 0;

  for (int row = 0; row < k_rows; ++row) {
    EXPECT_FLOAT_EQ(formation_shell_rank_amount(0.0F, row, k_rows), 0.0F);
    EXPECT_FLOAT_EQ(formation_shell_rank_amount(1.0F, row, k_rows), 1.0F)
        << "a formed shell is whole in every rank";
  }

  EXPECT_GT(formation_shell_rank_amount(0.3F, k_front, k_rows), 0.1F);
  EXPECT_FLOAT_EQ(formation_shell_rank_amount(0.3F, k_rear, k_rows), 0.0F)
      << "the rear rank waits while the front rank plants its shields";
  for (float amount = 0.05F; amount < 1.0F; amount += 0.05F) {
    float previous_rank = 2.0F;
    for (int row = k_front; row >= k_rear; --row) {
      float const here = formation_shell_rank_amount(amount, row, k_rows);
      EXPECT_LE(here, previous_rank + 1.0e-6F)
          << "no rank is further up than the rank in front of it";
      EXPECT_GE(here,
                formation_shell_rank_amount(amount - 0.05F, row, k_rows) - 1.0e-6F)
          << "and no rank goes backwards while the shell rises";
      previous_rank = here;
    }
  }

  EXPECT_FLOAT_EQ(formation_shell_rank_amount(0.5F, 0, 1),
                  formation_shell_rank_amount(0.5F, k_front, k_rows))
      << "a single rank moves like a front rank";
}

TEST(AnimationCoreGuardManifest, GuardFallbackUsesNationFrontShield) {
  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose({
                .has_left_hand_shield = true,
                .infantry_formation_unit = false,
                .formation_active = false,
                .guard_mode_active = false,
                .shield_family = Animation::GuardShieldFamily::Roman,
            }),
            Animation::ShieldFormationPose::RomanFront);

  EXPECT_EQ(Animation::resolve_humanoid_guard_shield_pose({
                .has_left_hand_shield = true,
                .infantry_formation_unit = true,
                .formation_active = true,
                .shield_family = Animation::GuardShieldFamily::Carthage,
                .row = 1,
                .col = 1,
                .rows = 3,
                .cols = 3,
            }),
            Animation::ShieldFormationPose::CarthageFront);
}

TEST(AnimationCoreGuardManifest, EveryRankOfAShieldFormationSharesOneGrip) {
  using Pose = Animation::ShieldFormationPose;
  auto const roman = Animation::guard_shield_pitch_degrees(Pose::RomanFront);
  auto const carthage = Animation::guard_shield_pitch_degrees(Pose::CarthageFront);
  EXPECT_GT(roman, -25.0F);
  EXPECT_LT(roman, 0.0F);
  EXPECT_LT(carthage, roman);
  for (auto const pose : {Pose::RomanFront,
                          Pose::RomanTop,
                          Pose::RomanLeft,
                          Pose::RomanRight,
                          Pose::RomanRear}) {
    EXPECT_EQ(Animation::guard_shield_attachment_pose(pose), Pose::RomanFront);
    EXPECT_FLOAT_EQ(Animation::guard_shield_pitch_degrees(pose), roman);
  }
  for (auto const pose :
       {Pose::CarthageFront, Pose::CarthageLeft, Pose::CarthageRight}) {
    EXPECT_EQ(Animation::guard_shield_attachment_pose(pose), Pose::CarthageFront);
    EXPECT_FLOAT_EQ(Animation::guard_shield_pitch_degrees(pose), carthage);
  }
}

namespace {

template <typename Sample>
void expect_pose_channel_continuity(Sample sample,
                                    std::initializer_list<float> boundaries) {
  for (float const phase : boundaries) {
    auto const before = sample(phase - 0.00001F);
    auto const after = sample(phase + 0.00001F);
    ASSERT_EQ(before.size(), after.size());
    for (std::size_t i = 0; i < before.size(); ++i) {
      EXPECT_NEAR(before[i], after[i], 0.001F) << "phase " << phase << " channel " << i;
      EXPECT_TRUE(std::isfinite(after[i]));
    }
  }
  auto const start = sample(0.0F);
  auto const finish = sample(1.0F);
  for (std::size_t i = 0; i < start.size(); ++i) {
    EXPECT_NEAR(start[i], finish[i], 0.0001F) << "loop channel " << i;
  }
}

} // namespace

TEST(WeaponPoseContinuity, InfantryCutsAndThrustsJoinWithoutHandOrBodyPops) {
  using Kind = Animation::HumanoidWeaponAttackKind;
  for (auto kind : {Kind::SwordSlash,
                    Kind::CombatSwordSlash,
                    Kind::SpearThrust,
                    Kind::SpearThrustFromHold}) {
    for (std::uint8_t variant = 0; variant < 3; ++variant) {
      SCOPED_TRACE(static_cast<int>(kind));
      SCOPED_TRACE(static_cast<int>(variant));
      expect_pose_channel_continuity(
          [&](float phase) {
            auto const s =
                Animation::resolve_humanoid_weapon_attack_pose({.kind = kind,
                                                                .attack_phase = phase,
                                                                .variant = variant,
                                                                .shoulder_y = 1.2F,
                                                                .waist_y = 0.75F});
            return std::array{s.right_hand.x,
                              s.right_hand.y,
                              s.right_hand.z,
                              s.left_hand.x,
                              s.left_hand.y,
                              s.left_hand.z,
                              s.blade_direction.x,
                              s.blade_direction.y,
                              s.blade_direction.z,
                              s.shoulder_r_z_delta,
                              s.shoulder_l_z_delta,
                              s.shoulder_r_y_delta,
                              s.shoulder_l_y_delta,
                              s.pelvis_z_delta,
                              s.pelvis_y_delta,
                              s.head_z_delta,
                              s.foot_r_z_delta,
                              s.foot_l_z_delta};
          },
          {0.10F, 0.18F, 0.32F, 0.34F, 0.42F, 0.58F, 0.62F, 0.76F, 0.90F});
    }
  }
}

TEST(WeaponPoseContinuity, MountedCutsKeepReinHeadAndTorsoThroughRecovery) {
  expect_pose_channel_continuity(
      [](float phase) {
        auto const s =
            Animation::resolve_mounted_sword_strike_pose({.attack_phase = phase});
        return std::array{s.right_hand.forward,
                          s.right_hand.right,
                          s.right_hand.up,
                          s.torso_twist,
                          s.side_lean,
                          s.forward_lean,
                          s.torso_commit,
                          s.counter_lift,
                          s.shoulder_dip,
                          s.left_hand_up_offset,
                          s.head_forward_tilt,
                          s.head_side_tilt};
      },
      {0.22F, 0.42F, 0.68F, 0.84F});
}

TEST(WeaponPoseContinuity, MountedThrustKeepsBothHandsAndHeadThroughRecovery) {
  expect_pose_channel_continuity(
      [](float phase) {
        auto const s =
            Animation::resolve_mounted_spear_thrust_pose({.attack_phase = phase});
        return std::array{s.right_hand.forward,
                          s.right_hand.right,
                          s.right_hand.up,
                          s.left_hand.forward,
                          s.left_hand.right,
                          s.left_hand.up,
                          s.forward_lean,
                          s.torso_twist,
                          s.shoulder_drop,
                          s.torso_compression,
                          s.head_forward_tilt};
      },
      {0.20F, 0.30F, 0.50F, 0.65F});
}

TEST(WeaponPoseContinuity, BowsReleaseBackwardsBeforeReturningToNock) {
  expect_pose_channel_continuity(
      [](float phase) {
        auto const s = Animation::resolve_humanoid_bow_draw_pose(
            {.draw_phase = phase, .jitter_seed = 0.35F, .shoulder_y = 1.2F});
        return std::array{s.right_hand.x,
                          s.right_hand.y,
                          s.right_hand.z,
                          s.string_fingers.x,
                          s.string_fingers.y,
                          s.string_fingers.z,
                          s.shoulder_l_y_delta,
                          s.shoulder_r_y_delta,
                          s.pelvis_z_delta,
                          s.head_z_delta};
      },
      {0.19F, 0.35F, 0.50F, 0.58F, 0.72F, 0.88F});
  expect_pose_channel_continuity(
      [](float phase) {
        auto const s = Animation::resolve_mounted_bow_draw_pose({.draw_phase = phase});
        return std::array{s.right_hand.z,
                          s.right_hand.x,
                          s.right_hand.y,
                          s.string_fingers.z,
                          s.string_fingers.x,
                          s.string_fingers.y,
                          s.shoulder_turn};
      },
      {0.19F, 0.35F, 0.50F, 0.58F, 0.72F, 0.88F});
  auto const draw = Animation::resolve_humanoid_bow_draw_pose({.draw_phase = 0.50F});
  auto const release = Animation::resolve_humanoid_bow_draw_pose({.draw_phase = 0.58F});
  EXPECT_LT(release.string_fingers.z, draw.string_fingers.z);
  auto const mounted_draw =
      Animation::resolve_mounted_bow_draw_pose({.draw_phase = 0.50F});
  auto const mounted_release =
      Animation::resolve_mounted_bow_draw_pose({.draw_phase = 0.58F});
  EXPECT_LT(mounted_release.string_fingers.z, mounted_draw.string_fingers.z);
}

TEST(AnimationCoreAttackPoseManifest, CombatSwordVariantOwnsReachAndBodyDrive) {
  auto const sample = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::CombatSwordSlash,
      .attack_phase = 0.62F,
      .variant = 0U,
      .reach_scale = 1.20F,
      .attack_emphasis = 1.25F,
      .finisher_attack = true,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_GT(sample.right_hand.z, 0.25F);
  EXPECT_GT(sample.left_hand.z, 0.25F);
  EXPECT_GT(sample.shoulder_r_z_delta, 0.0F);
  EXPECT_GT(sample.pelvis_z_delta, 0.0F);
  EXPECT_LT(sample.pelvis_y_delta, 0.0F);
  // The rear foot drives by pivoting on its planted ball, not by sliding back.
  EXPECT_LT(sample.foot_pitch_l_delta, 0.0F);
  EXPECT_EQ(sample.foot_l_z_delta, 0.0F);
}

TEST(AnimationCoreAttackPoseManifest, FrontFootLandsBeforeContactAndStaysPlanted) {
  using Kind = Animation::HumanoidWeaponAttackKind;
  for (auto kind : {Kind::CombatSwordSlash, Kind::SpearThrust}) {
    auto sample = [kind](float phase) {
      return Animation::resolve_humanoid_weapon_attack_pose(
          {.kind = kind, .attack_phase = phase, .shoulder_y = 1.20F, .waist_y = 0.75F});
    };
    EXPECT_GT(sample(0.30F).foot_r_y_delta, 0.05F);
    auto const plant = sample(0.44F);
    EXPECT_GT(plant.foot_r_z_delta, 0.10F);
    for (float phase : {0.44F, 0.52F, 0.60F, 0.65F}) {
      auto const hit = sample(phase);
      EXPECT_FLOAT_EQ(hit.foot_r_y_delta, 0.0F);
      EXPECT_FLOAT_EQ(hit.foot_r_z_delta, plant.foot_r_z_delta);
      EXPECT_FLOAT_EQ(hit.foot_r_x_delta, plant.foot_r_x_delta);
    }
    EXPECT_GT(sample(0.82F).foot_r_y_delta, 0.05F);
    EXPECT_FLOAT_EQ(sample(1.0F).foot_r_z_delta, 0.0F);
  }
}

TEST(AnimationCoreAttackPoseManifest, CombatSwordSpendsLateCycleInFollowThrough) {
  auto const early_followthrough = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::CombatSwordSlash,
      .attack_phase = 0.68F,
      .variant = 0U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  auto const late_followthrough = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::CombatSwordSlash,
      .attack_phase = 0.86F,
      .variant = 0U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  auto const brief_recovery = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::CombatSwordSlash,
      .attack_phase = 0.98F,
      .variant = 0U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_GT(
      std::abs(late_followthrough.right_hand.x - early_followthrough.right_hand.x),
      0.02F);
  EXPECT_LT(brief_recovery.right_hand.z, late_followthrough.right_hand.z);
}

TEST(AnimationCoreAttackPoseManifest, SwordSlashVariantCanReverseDirection) {
  auto const right_to_left = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SwordSlash,
      .attack_phase = 0.58F,
      .variant = 0U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  auto const left_to_right = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SwordSlash,
      .attack_phase = 0.58F,
      .variant = 1U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_LT(right_to_left.right_hand.x, left_to_right.right_hand.x);
  EXPECT_GT(right_to_left.shoulder_r_z_delta, left_to_right.shoulder_r_z_delta);
}

TEST(AnimationCoreAttackPoseManifest, SpearVariantExposesOffhandGripPolicy) {
  auto const thrust = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SpearThrust,
      .attack_phase = 0.50F,
      .variant = 1U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_TRUE(thrust.spear_grip.active());

  EXPECT_GT(thrust.right_hand.y, 0.75F);
  EXPECT_LT(thrust.right_hand.y, 1.20F);
  EXPECT_GT(thrust.right_hand.z, 0.40F);
  EXPECT_LT(thrust.right_hand.z, 0.55F);
  EXPECT_GT(thrust.foot_r_z_delta, 0.0F);
  EXPECT_GT(thrust.spear_grip.spacing, 0.25F);
  EXPECT_NEAR(thrust.left_hand.x - thrust.right_hand.x,
              thrust.spear_grip.direction.x * thrust.spear_grip.spacing,
              1e-5F);
}

TEST(AnimationCoreAttackPoseManifest, ArcherMeleeUsesTwoHandedBowDrive) {
  auto const chamber = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::BowMeleeStrike,
      .attack_phase = 0.20F,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  auto const contact = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::BowMeleeStrike,
      .attack_phase = 0.60F,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_GT(contact.right_hand.z, chamber.right_hand.z + 0.35F);
  EXPECT_GT(contact.left_hand.z, chamber.left_hand.z + 0.35F);
  EXPECT_LT(std::abs(contact.right_hand.x - contact.left_hand.x), 0.45F);
  EXPECT_GT(contact.foot_r_z_delta, 0.0F);
  EXPECT_FALSE(contact.spear_grip.active());
}

TEST(AnimationCoreClipManifest, InfantryAndMountedSpearClipsAreNotCrossWired) {
  auto const infantry = Animation::humanoid_clip_manifest();
  auto const rider = Animation::rider_clip_manifest();
  auto const spear_state = Animation::state_index(Animation::StateId::AttackSpear);

  EXPECT_EQ(infantry.clips[spear_state], Animation::k_humanoid_attack_spear_a_clip);
  EXPECT_EQ(infantry.variant_counts[spear_state],
            Animation::k_humanoid_attack_spear_variant_count);
  EXPECT_EQ(rider.clips[spear_state], Animation::k_humanoid_riding_spear_thrust_clip);
  EXPECT_EQ(rider.variant_counts[spear_state], 1U);
}

TEST(AnimationCoreAttackPoseManifest, SpearVariantOwnsOffhandDirectionDuringStrike) {
  auto const sample = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SpearThrust,
      .attack_phase = 0.40F,
      .variant = 0U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_TRUE(sample.spear_grip.active());
  EXPECT_LT(std::abs(sample.spear_grip.direction.y), 0.20F);
  EXPECT_GT(sample.spear_grip.direction.z, 0.98F);
}

TEST(AnimationCoreAttackPoseManifest, SpearDirectionBlendsHoldAndStrikePolicy) {
  auto const idle = Animation::resolve_humanoid_spear_direction({});
  EXPECT_NEAR(idle.x, 0.0493264F, 0.0001F);
  EXPECT_NEAR(idle.y, 0.542590F, 0.0001F);
  EXPECT_NEAR(idle.z, 0.838548F, 0.0001F);

  auto const held = Animation::resolve_humanoid_spear_direction({
      .hold_blend = 1.0F,
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.40F,
  });
  EXPECT_NEAR(held.x, 0.0453777F, 0.001F);
  EXPECT_NEAR(held.y, 0.4174751F, 0.001F);
  EXPECT_NEAR(held.z, 0.9075546F, 0.001F);
  EXPECT_GT(held.y, 0.30F);
  EXPECT_LT(held.y, idle.y);

  auto const strike = Animation::resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.40F,
  });
  EXPECT_LT(std::abs(strike.y), 0.20F);
  EXPECT_GT(strike.z, 0.98F);
}

TEST(AnimationCoreAttackPoseManifest, SpearDirectionHoldsThroughPiercingContact) {
  auto const before_contact = Animation::resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.49F,
  });
  auto const at_contact = Animation::resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.50F,
  });
  auto const held_contact = Animation::resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.64F,
  });

  EXPECT_NEAR(before_contact.x, at_contact.x, 0.01F);
  EXPECT_NEAR(before_contact.y, at_contact.y, 0.01F);
  EXPECT_NEAR(before_contact.z, at_contact.z, 0.01F);
  EXPECT_GT(at_contact.y, 0.05F);
  EXPECT_GT(at_contact.z, 0.98F);
  EXPECT_GT(held_contact.z, 0.98F);
  EXPECT_GT(held_contact.y, 0.15F);
}

TEST(AnimationCoreAttackPoseManifest, InfantryAndMountedSpearsUseDifferentHeights) {
  auto const infantry = Animation::resolve_humanoid_spear_direction({
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.52F,
  });
  auto const mounted = Animation::resolve_humanoid_spear_direction({
      .is_mounted = true,
      .is_attacking = true,
      .is_melee = true,
      .attack_phase = 0.52F,
  });

  EXPECT_GT(infantry.y, 0.05F);
  EXPECT_LT(mounted.y, -0.25F);
  EXPECT_GT(infantry.z, 0.98F);
  EXPECT_GT(mounted.z, 0.95F);
}

TEST(AnimationCoreAttackPoseManifest, ClassicSpearThrustOwnsBodyDrive) {
  auto const sample = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SpearThrust,
      .attack_phase = 0.52F,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_TRUE(sample.spear_grip.active());
  EXPECT_GT(sample.right_hand.z, 0.40F);
  EXPECT_LT(sample.right_hand.z, 0.55F);
  EXPECT_GT(sample.shoulder_r_z_delta, 0.0F);
  EXPECT_GT(sample.foot_r_z_delta, 0.0F);
  EXPECT_GT(sample.spear_grip.spacing, 0.25F);
  EXPECT_NEAR(sample.left_hand.y - sample.right_hand.y,
              sample.spear_grip.direction.y * sample.spear_grip.spacing,
              1e-5F);
  EXPECT_GT(sample.spear_grip.direction.z, 0.98F);
}

TEST(AnimationCoreAttackPoseManifest, InfantrySpearChambersAtTheHipThenDrivesThrough) {
  auto sample_at = [](float phase) {
    return Animation::resolve_humanoid_weapon_attack_pose({
        .kind = Animation::HumanoidWeaponAttackKind::SpearThrust,
        .attack_phase = phase,
        .shoulder_y = 1.20F,
        .waist_y = 0.75F,
    });
  };

  auto const guard = sample_at(0.0F);
  auto const chamber = sample_at(0.20F);
  auto const contact = sample_at(0.58F);
  auto const recovery = sample_at(0.88F);

  EXPECT_LT(chamber.right_hand.y, guard.right_hand.y - 0.15F);
  EXPECT_LT(chamber.right_hand.z, guard.right_hand.z);
  EXPECT_GT(contact.right_hand.z, chamber.right_hand.z + 0.40F);
  EXPECT_GT(contact.left_hand.z, chamber.left_hand.z + 0.40F);
  EXPECT_GT(contact.right_hand.y, chamber.right_hand.y + 0.10F);
  EXPECT_LT(recovery.right_hand.z, contact.right_hand.z);
  EXPECT_LT(recovery.left_hand.z, contact.left_hand.z);
  EXPECT_GT(contact.foot_r_z_delta, chamber.foot_r_z_delta);
  EXPECT_GT(contact.spear_grip.direction.y, 0.05F);
  EXPECT_LT(std::abs(contact.spear_grip.direction.y - guard.spear_grip.direction.y),
            0.001F);
}

TEST(AnimationCoreAttackPoseManifest, SpearVariantsShareTheInfantryThrustContract) {
  for (std::uint8_t variant = 0U; variant < 3U; ++variant) {
    auto const sample = Animation::resolve_humanoid_weapon_attack_pose({
        .kind = Animation::HumanoidWeaponAttackKind::SpearThrust,
        .attack_phase = 0.58F,
        .variant = variant,
        .shoulder_y = 1.20F,
        .waist_y = 0.75F,
    });
    EXPECT_GT(sample.right_hand.z, 0.40F);
    EXPECT_GT(sample.left_hand.z, sample.right_hand.z);
    EXPECT_GT(sample.spear_grip.direction.y, 0.05F);
  }
}

TEST(AnimationCoreAttackPoseManifest, HoldSpearThrustAppliesHoldDepth) {
  auto const upright = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SpearThrustFromHold,
      .attack_phase = 0.45F,
      .hold_depth = 0.0F,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  auto const crouched = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::SpearThrustFromHold,
      .attack_phase = 0.45F,
      .hold_depth = 1.0F,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });

  EXPECT_TRUE(crouched.spear_grip.active());
  EXPECT_LT(crouched.right_hand.y, upright.right_hand.y);
  EXPECT_GT(crouched.right_hand.z, 0.55F);
  EXPECT_LT(crouched.right_hand.z, 0.70F);
  EXPECT_GT(crouched.shoulder_r_z_delta, 0.0F);
  EXPECT_LT(crouched.spear_grip.spacing, -0.20F);
  EXPECT_LT(crouched.left_hand.z, crouched.right_hand.z);
}

TEST(HumanoidPoseController, SpearAttackStaysWithinReachAndKeepsBodyPlanted) {
  using HP = Render::GL::HumanProportions;
  float const k_max_arm_reach =
      Render::Humanoid::PosePrimitives::humanoid_arm_reach_limit(
          1.0F, Render::Humanoid::PosePrimitives::k_braced_arm_reach_fraction);
  std::vector<float> const phases{
      0.0F, 0.10F, 0.20F, 0.30F, 0.40F, 0.50F, 0.60F, 0.70F, 0.84F, 1.0F};

  auto neutral_pose = [] {
    Render::GL::HumanoidPose pose{};
    pose.head_pos = {0.0F, HP::HEAD_CENTER_Y, 0.0F};
    pose.neck_base = {0.0F, HP::NECK_BASE_Y, 0.0F};
    pose.shoulder_l = {-HP::SHOULDER_WIDTH * 0.5F, HP::SHOULDER_Y, 0.0F};
    pose.shoulder_r = {HP::SHOULDER_WIDTH * 0.5F, HP::SHOULDER_Y, 0.0F};
    pose.pelvis_pos = {0.0F, HP::WAIST_Y, 0.0F};
    return pose;
  };

  Render::GL::HumanoidAnimationContext const anim{};
  for (std::uint8_t variant = 0; variant < 3; ++variant) {
    for (float const phase : phases) {
      auto pose = neutral_pose();
      Render::GL::HumanoidPoseController controller(pose, anim);
      controller.spear_thrust_variant(phase, variant);

      EXPECT_LE((pose.hand_r - pose.shoulder_r).length(), k_max_arm_reach + 1.0e-5F)
          << "variant=" << unsigned(variant) << " phase=" << phase;
      EXPECT_LE((pose.hand_l - pose.shoulder_l).length(), k_max_arm_reach + 1.0e-5F)
          << "variant=" << unsigned(variant) << " phase=" << phase;
      Render::Humanoid::BonePalette palette{};
      Render::Humanoid::evaluate_skeleton(pose, QVector3D(1.0F, 0.0F, 0.0F), palette);
      auto const shoulder_l =
          static_cast<std::size_t>(Render::Humanoid::HumanoidBone::ShoulderL);
      auto const hand_l =
          static_cast<std::size_t>(Render::Humanoid::HumanoidBone::HandL);
      auto const shoulder_r =
          static_cast<std::size_t>(Render::Humanoid::HumanoidBone::ShoulderR);
      auto const hand_r =
          static_cast<std::size_t>(Render::Humanoid::HumanoidBone::HandR);
      EXPECT_LE((palette[hand_l].column(3).toVector3D() -
                 palette[shoulder_l].column(3).toVector3D())
                    .length(),
                k_max_arm_reach + 1.0e-5F);
      EXPECT_LE((palette[hand_r].column(3).toVector3D() -
                 palette[shoulder_r].column(3).toVector3D())
                    .length(),
                k_max_arm_reach + 1.0e-5F);
      EXPECT_LT(std::abs(pose.head_pos.z() - pose.pelvis_pos.z()), 0.12F)
          << "variant=" << unsigned(variant) << " phase=" << phase;
      EXPECT_GT(pose.head_pos.y(), pose.shoulder_l.y() + 0.12F)
          << "variant=" << unsigned(variant) << " phase=" << phase;
    }
  }

  auto contact_pose = neutral_pose();
  Render::GL::HumanoidPoseController controller(contact_pose, anim);
  controller.spear_thrust_variant(0.55F, 0U);
  EXPECT_GT(contact_pose.hand_l.z() - contact_pose.hand_r.z(), 0.0F);
}

TEST(AnimationCoreAttackPoseManifest, BasicMeleeStrikeOwnsGenericHitCurve) {
  auto const guard = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::BasicMeleeStrike,
      .attack_phase = 0.0F,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  EXPECT_GT(guard.left_hand.y, 1.25F);
  EXPECT_GT(guard.right_hand.y, 1.25F);
  EXPECT_GT(guard.left_hand.z, 0.20F);
  EXPECT_GT(guard.right_hand.z, 0.20F);
  EXPECT_LT(guard.pelvis_y_delta, 0.0F);
  EXPECT_GT(guard.foot_l_z_delta, guard.foot_r_z_delta);

  auto contact = [](std::uint8_t variant) {
    return Animation::resolve_humanoid_weapon_attack_pose({
        .kind = Animation::HumanoidWeaponAttackKind::BasicMeleeStrike,
        .attack_phase = 0.50F,
        .variant = variant,
        .shoulder_y = 1.20F,
        .waist_y = 0.75F,
    });
  };
  auto const jab = contact(0U);
  auto const cross = contact(1U);
  auto const hook = contact(2U);

  EXPECT_GT(jab.left_hand.z, 0.70F);
  EXPECT_LT(jab.right_hand.z, 0.35F);
  EXPECT_GT(cross.right_hand.z, 0.74F);
  EXPECT_LT(cross.left_hand.z, 0.35F);
  EXPECT_GT(cross.shoulder_r_z_delta - cross.shoulder_l_z_delta, 0.10F);
  EXPECT_GT(hook.left_hand.x, 0.08F);
  EXPECT_GT(hook.left_hand.z, 0.50F);
  EXPECT_LT(hook.left_hand.z, jab.left_hand.z);

  auto const recovered = Animation::resolve_humanoid_weapon_attack_pose({
      .kind = Animation::HumanoidWeaponAttackKind::BasicMeleeStrike,
      .attack_phase = 1.0F,
      .variant = 2U,
      .shoulder_y = 1.20F,
      .waist_y = 0.75F,
  });
  EXPECT_NEAR(recovered.left_hand.x, guard.left_hand.x, 0.0001F);
  EXPECT_NEAR(recovered.left_hand.y, guard.left_hand.y, 0.0001F);
  EXPECT_NEAR(recovered.left_hand.z, guard.left_hand.z, 0.0001F);
  EXPECT_NEAR(recovered.right_hand.x, guard.right_hand.x, 0.0001F);
  EXPECT_NEAR(recovered.right_hand.y, guard.right_hand.y, 0.0001F);
  EXPECT_NEAR(recovered.right_hand.z, guard.right_hand.z, 0.0001F);
}

TEST(AnimationCoreAttackPoseManifest, HumanoidBowDrawStartsAtAimPose) {
  auto const sample = Animation::resolve_humanoid_bow_draw_pose({
      .draw_phase = 0.0F,
      .jitter_seed = 0.35F,
      .shoulder_y = 1.20F,
  });

  EXPECT_GT(sample.bow_up.z, 0.24F);
  EXPECT_GT(sample.bow_up.y, 0.92F);
  EXPECT_LT(sample.right_hand.y, sample.string_fingers.y);
  EXPECT_LT(sample.string_fingers.y, 1.20F);
  EXPECT_GT(sample.right_hand.z, 0.55F);
  EXPECT_GT(sample.string_fingers.z, 0.25F);
  EXPECT_GT(sample.shoulder_turn, 0.2F);
  EXPECT_FLOAT_EQ(Animation::bow_nock_depth(0.0F), Animation::k_bow_ready_depth);
  EXPECT_FLOAT_EQ(sample.pelvis_z_delta, 0.0F);
  EXPECT_LT(sample.string_elbow_pole.y, 0.0F);
}

TEST(AnimationCoreAttackPoseManifest, HumanoidBowDrawBuildsTension) {
  auto const sample = Animation::resolve_humanoid_bow_draw_pose({
      .draw_phase = 0.35F,
      .jitter_seed = 0.0F,
      .shoulder_y = 1.20F,
  });

  EXPECT_GT(sample.string_fingers.z, 0.05F);
  EXPECT_LT(sample.string_fingers.z, 0.44F);
  EXPECT_GT(sample.string_fingers.y, 1.30F);
  EXPECT_GT(sample.right_hand.z, 0.60F);
  EXPECT_LT(sample.shoulder_r_y_delta, 0.0F);
  EXPECT_GT(sample.shoulder_turn, 0.40F);
  EXPECT_GT(Animation::bow_nock_depth(0.35F), 0.45F);
  EXPECT_GT(sample.neck_z_delta, 0.0F);
  EXPECT_LT(sample.pelvis_z_delta, 0.0F);
}

TEST(AnimationCoreAttackPoseManifest, HumanoidBowDrawAnchorsTheStringHandAtTheFace) {
  constexpr float k_shoulder_y = 1.20F;
  auto const nocked = Animation::resolve_humanoid_bow_draw_pose(
      {.draw_phase = 0.0F, .shoulder_y = k_shoulder_y});
  auto const full = Animation::resolve_humanoid_bow_draw_pose(
      {.draw_phase = 0.50F, .shoulder_y = k_shoulder_y});
  auto const loosed = Animation::resolve_humanoid_bow_draw_pose(
      {.draw_phase = 0.58F, .shoulder_y = k_shoulder_y});

  auto const travel = [](Animation::PoseVec3 a, Animation::PoseVec3 b) {
    float const dx = a.x - b.x;
    float const dy = a.y - b.y;
    float const dz = a.z - b.z;
    return std::sqrt((dx * dx) + (dy * dy) + (dz * dz));
  };
  EXPECT_GT(travel(nocked.string_fingers, full.string_fingers), 0.35F);
  EXPECT_LT(full.string_fingers.z, 0.10F);
  EXPECT_GT(full.string_fingers.y, k_shoulder_y + 0.10F);
  EXPECT_LT(full.string_fingers.x, 0.0F);
  EXPECT_GT(full.right_hand.y, nocked.right_hand.y + 0.10F);
  EXPECT_LT(full.string_elbow_pole.y, 0.0F);
  EXPECT_LT(full.string_elbow_pole.z, 0.0F);
  EXPECT_LT(loosed.string_fingers.z, full.string_fingers.z - 0.10F);
}

TEST(AnimationCoreAttackPoseManifest, ArcherMeleeVariantsAreDistinctBowStrikes) {
  auto const sample = [](std::uint8_t variant, float phase) {
    return Animation::resolve_humanoid_weapon_attack_pose({
        .kind = Animation::HumanoidWeaponAttackKind::BowMeleeStrike,
        .attack_phase = phase,
        .variant = variant,
        .shoulder_y = 1.20F,
        .waist_y = 0.75F,
    });
  };
  for (std::uint8_t variant = 0U; variant < 3U; ++variant) {
    auto const strike = sample(variant, 0.50F);
    EXPECT_TRUE(strike.has_blade_direction) << int(variant);
    EXPECT_FALSE(strike.spear_grip.active()) << int(variant);
  }

  auto const sweep_chamber = sample(1U, 0.30F);
  auto const sweep_strike = sample(1U, 0.50F);
  EXPECT_GT(sweep_chamber.right_hand.x, 0.25F);
  EXPECT_LT(sweep_strike.right_hand.x, 0.0F);
  EXPECT_GT(sweep_chamber.blade_direction.x, 0.3F);
  EXPECT_LT(sweep_strike.blade_direction.x, -0.5F);

  auto const chop_chamber = sample(2U, 0.30F);
  auto const chop_strike = sample(2U, 0.50F);
  EXPECT_GT(chop_chamber.right_hand.y, 1.20F + 0.30F);
  EXPECT_LT(chop_strike.right_hand.y, 1.20F);
  EXPECT_LT(chop_chamber.blade_direction.z, -0.5F);
  EXPECT_LT(chop_strike.blade_direction.y, 0.0F);
  EXPECT_GT(chop_strike.blade_direction.z, 0.8F);

  auto const ram_strike = sample(0U, 0.50F);
  EXPECT_GT(std::abs(ram_strike.blade_direction.x), 0.9F);
  EXPECT_GT(ram_strike.right_hand.z, 0.55F);
}

TEST(AnimationCoreAttackPoseManifest, HumanoidBowDrawRecoversToAimPose) {
  auto const sample = Animation::resolve_humanoid_bow_draw_pose({
      .draw_phase = 1.0F,
      .jitter_seed = 0.15F,
      .shoulder_y = 1.20F,
  });

  auto const ready = Animation::resolve_humanoid_bow_draw_pose({.shoulder_y = 1.20F});
  EXPECT_FLOAT_EQ(sample.string_fingers.x, ready.string_fingers.x);
  EXPECT_FLOAT_EQ(sample.string_fingers.y, ready.string_fingers.y);
  EXPECT_FLOAT_EQ(sample.string_fingers.z, ready.string_fingers.z);
  EXPECT_FLOAT_EQ(sample.right_hand.x, ready.right_hand.x);
  EXPECT_FLOAT_EQ(sample.right_hand.y, ready.right_hand.y);
  EXPECT_FLOAT_EQ(sample.right_hand.z, ready.right_hand.z);
  EXPECT_FLOAT_EQ(sample.shoulder_turn, ready.shoulder_turn);
  EXPECT_FLOAT_EQ(Animation::bow_nock_depth(1.0F), 0.0F);
  EXPECT_NEAR(sample.head_z_delta, 0.0F, 0.0001F);
}

TEST(AnimationCoreAttackPoseManifest, ConstructionSawOwnsGripAndBodyDeltas) {
  auto const sample = Animation::resolve_humanoid_construction_pose({
      .kind = Animation::HumanoidConstructionPoseKind::Saw,
      .work_phase = 0.25F,
      .jitter_seed = 0.0F,
      .shoulder_y = 1.20F,
  });

  EXPECT_TRUE(sample.use_two_handed_grip);
  EXPECT_NEAR(sample.grip_center.x, 0.04F, 0.0001F);
  EXPECT_NEAR(sample.grip_center.y, 1.086F, 0.0001F);
  EXPECT_NEAR(sample.grip_center.z, 0.632F, 0.0001F);
  EXPECT_NEAR(sample.hand_separation, 0.25F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_r_z_delta, 0.095F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_l_y_delta, -0.04F, 0.0001F);
  EXPECT_NEAR(sample.pelvis_x_delta, 0.018F, 0.0001F);
  EXPECT_LT(sample.pelvis_y_delta, 0.0F);
  EXPECT_LT(sample.pelvis_z_delta, 0.0F);
  EXPECT_FLOAT_EQ(sample.foot_l_z_delta, -0.030F);
  EXPECT_FLOAT_EQ(sample.foot_r_z_delta, 0.045F);
}

TEST(AnimationCoreAttackPoseManifest, ConstructionChiselOwnsStandingStrikePose) {
  auto const sample = Animation::resolve_humanoid_construction_pose({
      .kind = Animation::HumanoidConstructionPoseKind::Chisel,
      .work_phase = 0.47F,
      .shoulder_y = 1.20F,
  });

  EXPECT_FALSE(sample.use_two_handed_grip);
  EXPECT_FLOAT_EQ(sample.left_hand.x, -0.05F);
  EXPECT_FLOAT_EQ(sample.left_hand.y, 1.06F);
  EXPECT_FLOAT_EQ(sample.left_hand.z, 0.48F);
  EXPECT_NEAR(sample.right_hand.x, 0.12F, 0.0001F);
  EXPECT_NEAR(sample.right_hand.y, 1.165F, 0.0001F);
  EXPECT_NEAR(sample.right_hand.z, 0.38F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_r_y_delta, 0.02F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_l_z_delta, 0.0525F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.foot_r_z_delta, 0.03F);
}

TEST(AnimationCoreAttackPoseManifest, ConstructionChiselOwnsKneelingStrikePose) {
  auto const sample = Animation::resolve_humanoid_construction_pose({
      .kind = Animation::HumanoidConstructionPoseKind::KneelingChisel,
      .work_phase = 0.60F,
      .shoulder_y = 1.20F,
  });

  EXPECT_FLOAT_EQ(sample.left_hand.y, 1.01F);
  EXPECT_FLOAT_EQ(sample.right_hand.x, 0.09F);
  EXPECT_FLOAT_EQ(sample.right_hand.y, 1.04F);
  EXPECT_FLOAT_EQ(sample.right_hand.z, 0.58F);
  EXPECT_NEAR(sample.shoulder_l_y_delta, -0.02F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_r_y_delta, 0.02F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_r_z_delta, 0.12F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.foot_r_z_delta, 0.0F);
}

TEST(AnimationCoreHoldPoseManifest, SpearIdleExposesOffhandGripContract) {
  auto const sample = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::SpearIdle,
      .shoulder_y = 1.20F,
  });

  EXPECT_TRUE(sample.spear_grip.active());

  EXPECT_FLOAT_EQ(sample.right_hand.x, 0.26F);
  EXPECT_FLOAT_EQ(sample.right_hand.y, 0.84F);
  EXPECT_FLOAT_EQ(sample.right_hand.z, 0.10F);
  EXPECT_FLOAT_EQ(sample.spear_grip.spacing, 0.44F);
  EXPECT_NEAR(sample.spear_grip.direction.x, 0.040F, 0.0001F);
  EXPECT_NEAR(sample.spear_grip.direction.y, 0.616F, 0.0001F);
  EXPECT_NEAR(sample.spear_grip.direction.z, 0.787F, 0.0001F);
  EXPECT_GT(sample.right_hand.x +
                sample.spear_grip.spacing * sample.spear_grip.direction.x,
            0.10F);
  EXPECT_LT(sample.right_hand.y +
                sample.spear_grip.spacing * sample.spear_grip.direction.y,
            1.32F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_x_delta, 0.025F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_z_delta, 0.020F);
}

TEST(AnimationCoreHoldPoseManifest, SpearBraceOwnsBodyReadinessDeltas) {
  auto const sample = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::SpearBrace,
      .shoulder_y = 1.20F,
  });

  EXPECT_TRUE(sample.spear_grip.active());
  EXPECT_FLOAT_EQ(sample.right_hand.x, 0.30F);
  EXPECT_FLOAT_EQ(sample.right_hand.y, 0.90F);
  EXPECT_FLOAT_EQ(sample.right_hand.z, 0.46F);
  EXPECT_FLOAT_EQ(sample.spear_grip.spacing, -0.24F);
  EXPECT_NEAR(sample.spear_grip.direction.x, 0.0453777F, 0.0001F);
  EXPECT_NEAR(sample.spear_grip.direction.y, 0.4174751F, 0.0001F);
  EXPECT_NEAR(sample.spear_grip.direction.z, 0.9075546F, 0.0001F);
  EXPECT_GT(sample.spear_grip.direction.y, 0.30F);
  EXPECT_LT(sample.spear_grip.direction.y, 0.55F);
  EXPECT_LT(sample.spear_grip.spacing, 0.0F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_y_delta, -0.05F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_z_delta, 0.08F);
  EXPECT_FLOAT_EQ(sample.neck_z_delta, 0.07F);
  EXPECT_FLOAT_EQ(sample.head_y_delta, -0.01F);
}

TEST(AnimationCoreHoldPoseManifest, BowRestAndSwordShieldCarryExposeStableTargets) {
  auto const bow = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::BowRest,
      .shoulder_y = 1.20F,
  });
  auto const shield_moving = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::SwordShieldCarry,
      .shoulder_y = 1.20F,
      .moving = true,
  });
  auto const shield_running = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::SwordShieldCarry,
      .shoulder_y = 1.20F,
      .moving = true,
      .running = true,
  });

  EXPECT_FALSE(bow.spear_grip.active());
  EXPECT_GT(bow.right_hand.x, 0.30F);
  EXPECT_GT(bow.right_hand.z, 0.20F);
  EXPECT_LT(bow.right_hand.y, 0.90F);
  EXPECT_LT(bow.left_hand.y, bow.right_hand.y);
  EXPECT_GT(bow.right_hand.x, bow.left_hand.x);
  EXPECT_LT(bow.right_hand.y, 1.20F);
  EXPECT_LT(bow.left_hand.y, 1.20F);

  auto const shield_idle = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::SwordShieldCarry,
      .shoulder_y = 1.20F,
  });

  EXPECT_NEAR(shield_moving.right_hand.x, 0.30F, 0.06F);
  EXPECT_NEAR(shield_moving.right_hand.y, 0.82F, 0.03F);
  EXPECT_NEAR(shield_moving.right_hand.z, 0.28F, 0.06F);
  EXPECT_NEAR(shield_moving.left_hand.x, -0.33F, 0.01F);
  EXPECT_NEAR(shield_moving.left_hand.y, 0.62F, 0.02F);
  EXPECT_LT(shield_moving.left_hand.y + 0.55F, 1.20F + 0.16F)
      << "The marching shield leaves a clear sightline over the rim";
  EXPECT_NEAR(shield_moving.left_hand.z, 0.20F, 0.03F);

  EXPECT_LT(shield_moving.right_hand.y, shield_idle.right_hand.y - 0.15F);
  EXPECT_LT(shield_moving.right_hand.z, shield_idle.right_hand.z - 0.15F);
  EXPECT_LT(shield_moving.left_hand.y, shield_idle.left_hand.y - 0.10F);
  EXPECT_LT(shield_moving.right_hand.y, shield_running.right_hand.y);
  EXPECT_LT(shield_moving.right_hand.z, shield_running.right_hand.z);
  EXPECT_LT(shield_running.right_hand.x, shield_idle.right_hand.x);
  EXPECT_LT(shield_running.right_hand.y, shield_idle.right_hand.y);
  EXPECT_GT(shield_running.right_hand.z, shield_idle.right_hand.z);
  EXPECT_GT(shield_running.left_hand.x, shield_idle.left_hand.x);
  EXPECT_GT(shield_running.left_hand.z, shield_idle.left_hand.z);
  EXPECT_GT(shield_running.shoulder_l_z_delta, 0.05F);

  ASSERT_TRUE(shield_moving.has_blade_direction);
  QVector3D const blade(shield_moving.blade_direction.x,
                        shield_moving.blade_direction.y,
                        shield_moving.blade_direction.z);
  ASSERT_GT(blade.length(), 0.5F);
  EXPECT_GT(blade.normalized().y(), 0.95F)
      << "the carried blade is upright and parallel to the body, not lowered "
         "or swung out to the side";

  ASSERT_TRUE(shield_moving.has_offhand_axis);
  QVector3D const offhand(shield_moving.offhand_axis.x,
                          shield_moving.offhand_axis.y,
                          shield_moving.offhand_axis.z);
  ASSERT_GT(offhand.length(), 0.5F);
  EXPECT_GT(offhand.normalized().y(), 0.95F)
      << "the shield hangs upright off the forearm";
}

TEST(AnimationCoreHoldPoseManifest, RunningCompactsEveryWeaponCarrySilhouette) {
  for (auto const kind : {Animation::HumanoidHeldPoseKind::SpearIdle,
                          Animation::HumanoidHeldPoseKind::CasterChannel,
                          Animation::HumanoidHeldPoseKind::StaveCarry}) {
    auto const walking = Animation::resolve_humanoid_held_pose({
        .kind = kind,
        .shoulder_y = 1.20F,
        .moving = true,
    });
    auto const running = Animation::resolve_humanoid_held_pose({
        .kind = kind,
        .shoulder_y = 1.20F,
        .moving = true,
        .running = true,
    });

    EXPECT_LT(running.right_hand.y, walking.right_hand.y) << static_cast<int>(kind);
    EXPECT_NE(running.right_hand.z, walking.right_hand.z) << static_cast<int>(kind);
    EXPECT_GT(running.head_z_delta, walking.head_z_delta) << static_cast<int>(kind);
  }
}

TEST(AnimationCoreHoldPoseManifest, ResourceCarryPlacesBothHandsAroundChestLoad) {
  auto const carry = Animation::resolve_humanoid_held_pose({
      .kind = Animation::HumanoidHeldPoseKind::ResourceCarry,
      .shoulder_y = Render::GL::HumanProportions::SHOULDER_Y,
  });

  EXPECT_FLOAT_EQ(carry.right_hand.x, Animation::k_resource_carry_hand_half_span);
  EXPECT_FLOAT_EQ(carry.left_hand.x, -Animation::k_resource_carry_hand_half_span);
  EXPECT_FLOAT_EQ(carry.right_hand.z, Animation::k_resource_carry_hand_z);
  EXPECT_GT(carry.right_hand.y, Render::GL::HumanProportions::WAIST_Y);
  EXPECT_LT(carry.right_hand.y, Render::GL::HumanProportions::CHEST_Y);
}

TEST(AnimationCoreHoldPoseManifest, GuardStanceOwnsFormationTargetsAndDeltas) {
  auto const top = Animation::resolve_humanoid_guard_stance_pose({
      .pose = Animation::ShieldFormationPose::RomanTop,
      .amount = 0.50F,
      .shoulder_y = 1.20F,
  });
  auto const inactive = Animation::resolve_humanoid_guard_stance_pose({
      .pose = Animation::ShieldFormationPose::RomanFront,
      .amount = 0.0F,
      .shoulder_y = 1.20F,
  });

  auto const front = Animation::resolve_humanoid_guard_stance_pose({
      .pose = Animation::ShieldFormationPose::RomanFront,
      .amount = 0.50F,
      .shoulder_y = 1.20F,
  });

  EXPECT_TRUE(top.active);
  EXPECT_FLOAT_EQ(top.blend_amount, 0.50F);
  EXPECT_GT(top.left_hand.y, 1.20F + 0.30F);
  EXPECT_GT(top.left_hand.y, front.left_hand.y);
  EXPECT_GT(top.shoulder_l_delta.y, 0.0F);
  EXPECT_GT(front.left_hand.z, top.left_hand.z);
  EXPECT_FALSE(inactive.active);
}

TEST(AnimationCorePosturePoseManifest, MicroIdleIsDeterministicAndMovesBreathingParts) {
  auto const first = Animation::resolve_humanoid_micro_idle_pose({
      .sample_time = 1.25F,
      .seed = 42U,
  });
  auto const second = Animation::resolve_humanoid_micro_idle_pose({
      .sample_time = 1.25F,
      .seed = 42U,
  });

  EXPECT_FLOAT_EQ(first.shoulder_l_y_delta, second.shoulder_l_y_delta);
  EXPECT_FLOAT_EQ(first.hand_r_y_delta, second.hand_r_y_delta);
  EXPECT_GT(std::abs(first.shoulder_l_y_delta) + std::abs(first.pelvis_x_delta) +
                std::abs(first.head_z_delta),
            0.0F);
}

TEST(AnimationCorePosturePoseManifest, KneelPoseOwnsAbsoluteLegPlacement) {
  auto const sample = Animation::resolve_humanoid_kneel_pose({
      .depth = 0.50F,
      .waist_y = 0.75F,
      .ground_y = 0.0F,
      .lower_leg_len = 0.52F,
      .foot_y_offset = 0.02F,
  });

  EXPECT_TRUE(sample.active);
  EXPECT_FLOAT_EQ(sample.pelvis.y, 0.55F);
  EXPECT_FLOAT_EQ(sample.knee_l.x, -0.11F);
  EXPECT_FLOAT_EQ(sample.knee_l.y, 0.035F);
  EXPECT_FLOAT_EQ(sample.knee_l.z, -0.03F);
  EXPECT_FLOAT_EQ(sample.foot_l.x, -0.135F);
  EXPECT_FLOAT_EQ(sample.foot_l.y, 0.02F);
  EXPECT_NEAR(sample.foot_l.z, -0.2718F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.knee_r.y, 0.43F);
  EXPECT_FLOAT_EQ(sample.foot_r.y, 0.02F);
  EXPECT_FLOAT_EQ(sample.foot_r.z, 0.14F);
  EXPECT_FLOAT_EQ(sample.upper_body.shoulder_l_y_delta, -0.20F);
  EXPECT_FLOAT_EQ(sample.upper_body.neck_z_delta, 0.012F);
}

TEST(AnimationCorePosturePoseManifest, KneelPoseRestsTheDownKneeOnItsOwnRadius) {
  auto const sample = Animation::resolve_humanoid_kneel_pose({
      .depth = 0.50F,
      .waist_y = 0.75F,
      .ground_y = 0.0F,
      .lower_leg_len = 0.52F,
      .foot_y_offset = 0.02F,
      .knee_radius = 0.06F,
  });

  EXPECT_TRUE(sample.active);
  EXPECT_FLOAT_EQ(sample.knee_l.y, 0.06F);
}

TEST(AnimationCorePosturePoseManifest,
     KneelTransitionStandingUpPushesRightFootAndHands) {
  auto const sample = Animation::resolve_humanoid_kneel_transition_pose({
      .progress = 0.175F,
      .standing_up = true,
  });

  EXPECT_FLOAT_EQ(sample.foot_r_z_delta, -0.04F);
  EXPECT_FLOAT_EQ(sample.knee_r_z_delta, -0.025F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_z_delta, 0.03F);
  EXPECT_FLOAT_EQ(sample.neck_z_delta, 0.027F);
  EXPECT_FLOAT_EQ(sample.hand_l_z_delta, 0.02F);
  EXPECT_FLOAT_EQ(sample.hand_r_z_delta, 0.02F);
}

TEST(AnimationCorePosturePoseManifest, HitFlinchOwnsBodyReactionDeltas) {
  auto const sample = Animation::resolve_humanoid_hit_flinch_pose({
      .intensity = 0.50F,
  });

  EXPECT_FLOAT_EQ(sample.head_z_delta, -0.03F);
  EXPECT_FLOAT_EQ(sample.head_y_delta, -0.01F);
  EXPECT_FLOAT_EQ(sample.neck_z_delta, -0.024F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_y_delta, -0.015F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_z_delta, -0.018F);
  EXPECT_FLOAT_EQ(sample.pelvis_y_delta, -0.006F);
}

TEST(AnimationCorePosturePoseManifest, LeanPoseNormalizesDirectionAndScalesBody) {
  auto const sample = Animation::resolve_humanoid_lean_pose({
      .direction = {0.0F, 0.0F, 2.0F},
      .amount = 0.50F,
  });

  EXPECT_FLOAT_EQ(sample.shoulder_l_z_delta, 0.06F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_z_delta, 0.06F);
  EXPECT_FLOAT_EQ(sample.neck_z_delta, 0.051F);
  EXPECT_FLOAT_EQ(sample.head_z_delta, 0.045F);
}

TEST(AnimationCorePosturePoseManifest, LookAtPoseMovesHeadAndNeckHorizontally) {
  auto const sample = Animation::resolve_humanoid_look_at_pose({
      .head_position = {0.0F, 0.0F, 0.0F},
      .target = {3.0F, 0.0F, 4.0F},
  });

  EXPECT_NEAR(sample.head_x_delta, 0.018F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.head_y_delta, 0.0F);
  EXPECT_NEAR(sample.head_z_delta, 0.024F, 0.0001F);
  EXPECT_NEAR(sample.neck_x_delta, 0.009F, 0.0001F);
  EXPECT_NEAR(sample.neck_z_delta, 0.012F, 0.0001F);
}

TEST(AnimationCorePosturePoseManifest, TorsoTiltOwnsBodyAndFrameDeltas) {
  auto const sample = Animation::resolve_humanoid_torso_tilt_pose({
      .heading_right = {1.0F, 0.0F, 0.0F},
      .heading_forward = {0.0F, 0.0F, 1.0F},
      .side_tilt = 0.02F,
      .forward_tilt = -0.04F,
  });

  EXPECT_FLOAT_EQ(sample.shoulder_l_x_delta, 0.02F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_z_delta, -0.04F);
  EXPECT_FLOAT_EQ(sample.neck_x_delta, 0.024F);
  EXPECT_FLOAT_EQ(sample.neck_z_delta, -0.048F);
  EXPECT_FLOAT_EQ(sample.head_x_delta, 0.03F);
  EXPECT_FLOAT_EQ(sample.head_z_delta, -0.06F);
  EXPECT_FLOAT_EQ(sample.torso_frame_origin_delta.x, 0.02F);
  EXPECT_FLOAT_EQ(sample.torso_frame_origin_delta.z, -0.04F);
  EXPECT_FLOAT_EQ(sample.head_frame_origin_delta.x, 0.03F);
  EXPECT_FLOAT_EQ(sample.head_frame_origin_delta.z, -0.06F);
}

TEST(AnimationCorePosturePoseManifest, MountedLeanOwnsSeatAxisBodyOffsets) {
  auto const sample = Animation::resolve_mounted_rider_lean_pose({
      .forward_lean = 0.50F,
      .side_lean = -0.50F,
  });

  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.forward, 0.075F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.right, -0.05F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_delta.forward, 0.075F);
  EXPECT_FLOAT_EQ(sample.neck_delta.forward, 0.0675F);
  EXPECT_FLOAT_EQ(sample.neck_delta.right, -0.045F);
  EXPECT_FLOAT_EQ(sample.head_forward_tilt, 0.20F);
  EXPECT_FLOAT_EQ(sample.head_side_tilt, -0.20F);
}

TEST(AnimationCorePosturePoseManifest, MountedChargeOwnsLeanAndCrouch) {
  auto const sample = Animation::resolve_mounted_rider_charge_pose({
      .intensity = 0.40F,
  });

  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.forward, 0.10F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.world_y, -0.032F);
  EXPECT_FLOAT_EQ(sample.neck_delta.forward, 0.085F);
  EXPECT_FLOAT_EQ(sample.neck_delta.world_y, -0.0256F);
}

TEST(AnimationCorePosturePoseManifest, MountedReiningClampsTensionAndLeansBack) {
  auto const sample = Animation::resolve_mounted_rider_reining_pose({
      .left_tension = 0.50F,
      .right_tension = 1.50F,
  });

  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.forward, -0.06F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_delta.forward, -0.06F);
  EXPECT_FLOAT_EQ(sample.neck_delta.forward, -0.054F);
}

TEST(AnimationCorePosturePoseManifest, MountedTorsoSculptOwnsCompressionAndTwist) {
  auto const sample = Animation::resolve_mounted_rider_torso_sculpt_pose({
      .compression = 0.50F,
      .twist = 0.50F,
      .shoulder_dip = -0.50F,
  });

  EXPECT_TRUE(sample.active);
  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.forward, -0.0375F);
  EXPECT_NEAR(sample.shoulder_l_delta.right, -0.01085F, 0.00001F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_delta.up, -0.015F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_delta.forward, -0.0375F);
  EXPECT_NEAR(sample.shoulder_r_delta.right, 0.01085F, 0.00001F);
  EXPECT_FLOAT_EQ(sample.shoulder_r_delta.up, 0.015F);
  EXPECT_FLOAT_EQ(sample.neck_delta.forward, -0.020625F);
  EXPECT_FLOAT_EQ(sample.neck_delta.up, 0.0048F);
  EXPECT_FLOAT_EQ(sample.head_delta.forward, -0.020625F);
  EXPECT_FLOAT_EQ(sample.head_delta.up, 0.0048F);
}

TEST(AnimationCoreAmbientPoseManifest, BlinksAreStaggeredAndIndependentOfPlaybackRate) {
  for (std::uint32_t seed : {0U, 17U, 48U, 12345U}) {
    std::array<float, 1200> sampled{};
    int closed_frames = 0;
    for (std::size_t i = 0; i < sampled.size(); ++i) {
      float const t = static_cast<float>(i) / 60.0F;
      float const lid = Animation::humanoid_blink(t, seed);
      EXPECT_GE(lid, 0.0F);
      EXPECT_LE(lid, 1.0F);
      if (lid > 0.95F) {
        ++closed_frames;
      }
      sampled[i] = lid;
    }
    EXPECT_GT(closed_frames, 3);
    EXPECT_LT(closed_frames, 30);
    for (int i = 299; i >= 0; --i) {
      EXPECT_FLOAT_EQ(Animation::humanoid_blink(static_cast<float>(i) / 15.0F, seed),
                      sampled[i * 4]);
    }
  }
}

TEST(AnimationCoreAmbientPoseManifest, PlantingTheFlagComesBeforeAnyIdle) {
  auto const rally = Animation::resolve_humanoid_ambient_selection({
      .flag_rally_active = true,
      .flag_rally_phase = -0.25F,
      .attacking = true,
      .seed = 0U,
      .idle_duration = 5.40F,
  });
  EXPECT_TRUE(rally.sample.active);
  EXPECT_EQ(rally.sample.type, Animation::HumanoidAmbientIdle::PlantFlag);
  EXPECT_FLOAT_EQ(rally.sample.phase, 0.0F);
  EXPECT_FLOAT_EQ(rally.sample.blend, 1.0F);
}

TEST(AnimationCoreAmbientPoseManifest, SelectionSuppressesAmbientWhileBusy) {
  using Inputs = Animation::HumanoidAmbientSelectionInputs;
  struct Case {
    const char* name;
    void (*apply)(Inputs&);
  };
  constexpr std::array<Case, 11> cases{{
      {"gathering or ordered",
       [](Inputs& in) {
         in.has_orders = true;
       }},
      {"in formation",
       [](Inputs& in) {
         in.in_formation = true;
       }},
      {"scripted",
       [](Inputs& in) {
         in.scripted = true;
       }},
      {"moving",
       [](Inputs& in) {
         in.has_locomotion = true;
       }},
      {"attacking",
       [](Inputs& in) {
         in.attacking = true;
       }},
      {"hold mode",
       [](Inputs& in) {
         in.in_hold_mode = true;
       }},
      {"guarding",
       [](Inputs& in) {
         in.guarding = true;
       }},
      {"constructing",
       [](Inputs& in) {
         in.constructing = true;
       }},
      {"healing",
       [](Inputs& in) {
         in.healing = true;
       }},
      {"dying",
       [](Inputs& in) {
         in.dying = true;
       }},
      {"routing",
       [](Inputs& in) {
         in.routing = true;
       }},
  }};

  for (auto const& c : cases) {
    Inputs inputs{};
    inputs.seed = 0U;
    inputs.idle_duration = 60.0F;
    inputs.sample_time = 60.0F;
    c.apply(inputs);
    for (bool mounted : {false, true}) {
      inputs.mounted = mounted;
      inputs.ambient_state.initialized = true;
      EXPECT_FALSE(Animation::humanoid_ambient_eligible(inputs)) << c.name;
      EXPECT_FALSE(Animation::resolve_humanoid_ambient_selection(inputs).sample.active)
          << c.name;
    }
  }

  Inputs resting{};
  resting.seed = 0U;
  resting.idle_duration = 60.0F;
  resting.sample_time = 60.0F;
  EXPECT_TRUE(Animation::humanoid_ambient_eligible(resting));
}

TEST(AnimationCoreAmbientPoseManifest, GestureTimingSurvivesTicksAcrossFadeBoundaries) {
  using Stage = Animation::HumanoidAmbientStage;
  // What rounding adds up to over three seconds of ticks.
  constexpr float k_rounding = 1.0e-4F;
  auto const play = [](int fps) {
    Animation::HumanoidAmbientTickInputs inputs{
        .previous = {.cooldown = 0.125F, .initialized = true},
        .eligible = true,
        .seed = 42U,
    };
    // The first quarter second spans settling, cooldown and the first 1/16 s
    // of the gesture. Each later sample should land on the same clip clock.
    for (int frame = 1; frame <= 3 * fps + fps / 4; ++frame) {
      inputs.sample_time = static_cast<float>(frame) / static_cast<float>(fps);
      inputs.idle_duration =
          Animation::k_ambient_min_idle_duration + inputs.sample_time - 0.0625F;
      auto const tick = Animation::resolve_humanoid_ambient_tick(inputs);
      inputs.previous = tick.state;
      if (frame == fps / 4) {
        EXPECT_EQ(tick.state.stage, Stage::BlendIn);
        EXPECT_NEAR(tick.sample.blend,
                    0.0625F / Animation::k_ambient_blend_in_duration,
                    k_rounding);
      }
      if (frame == 3 * fps) {
        EXPECT_EQ(tick.state.stage, Stage::BlendOut);
        EXPECT_NEAR(tick.sample.blend,
                    0.1875F / Animation::k_ambient_blend_out_duration,
                    k_rounding);
      }
    }
    EXPECT_EQ(inputs.previous.stage, Stage::Dormant);
    EXPECT_EQ(inputs.previous.play_count, 1U);
    return inputs.previous.cooldown;
  };
  EXPECT_NEAR(play(4), play(60), k_rounding);
}

TEST(AnimationCoreAmbientPoseManifest, TickSurvivesTimeJumpsWithoutTeleporting) {

  auto const first = Animation::resolve_humanoid_ambient_tick({
      .sample_time = 10.0F,
      .eligible = true,
      .seed = 5U,
      .idle_duration = 10.0F,
  });
  auto const jumped = Animation::resolve_humanoid_ambient_tick({
      .previous = first.state,
      .sample_time = 510.0F,
      .eligible = true,
      .seed = 5U,
      .idle_duration = 510.0F,
  });

  EXPECT_LE(jumped.state.blend,
            Animation::k_ambient_max_step / Animation::k_ambient_blend_in_duration +
                1.0e-4F);
  EXPECT_LE(jumped.state.clip_phase,
            Animation::k_ambient_max_step / Animation::k_ambient_clip_duration +
                1.0e-4F);
}

TEST(AnimationCoreAmbientPoseManifest, SitDownOwnsCrouchAndFootSpread) {
  auto const sample = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::SitDown,
      .phase = 0.50F,
  });

  EXPECT_FLOAT_EQ(sample.pelvis_y_delta, -0.18F);
  EXPECT_FLOAT_EQ(sample.shoulder_l_y_delta, -0.126F);
  EXPECT_FLOAT_EQ(sample.neck_y_delta, -0.1116F);
  EXPECT_FLOAT_EQ(sample.head_z_delta, 0.025F);
  EXPECT_FLOAT_EQ(sample.knee_l_z_delta, 0.09F);
  EXPECT_FLOAT_EQ(sample.foot_l_x_delta, -0.025F);
  EXPECT_FLOAT_EQ(sample.foot_r_x_delta, 0.025F);
}

TEST(AnimationCoreAmbientPoseManifest, RaiseWeaponOwnsHandAndHeadDeltas) {
  auto const sample = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::RaiseWeapon,
      .phase = 0.50F,
  });

  EXPECT_FLOAT_EQ(sample.hand_r_y_delta, 0.28F);
  EXPECT_FLOAT_EQ(sample.elbow_r_y_delta, 0.154F);
  EXPECT_NEAR(sample.hand_r_x_delta, 0.0F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.hand_r_z_delta, -0.06F);
  EXPECT_FLOAT_EQ(sample.hand_l_y_delta, 0.07F);
  EXPECT_FLOAT_EQ(sample.head_y_delta, 0.018F);
  EXPECT_FLOAT_EQ(sample.head_z_delta, -0.035F);
}

TEST(AnimationCoreAmbientPoseManifest, JumpScalesWithAirborneState) {
  auto const grounded = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::Jump,
      .phase = 0.46F,
      .airborne = false,
  });
  auto const airborne = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::Jump,
      .phase = 0.46F,
      .airborne = true,
  });

  EXPECT_NEAR(grounded.pelvis_y_delta, 0.083F, 0.0001F);
  EXPECT_NEAR(grounded.foot_l_y_delta, 0.0595F, 0.0001F);
  EXPECT_NEAR(grounded.hand_r_y_delta, 0.0225F, 0.0001F);
  EXPECT_GT(airborne.pelvis_y_delta, grounded.pelvis_y_delta);
  EXPECT_GT(airborne.foot_l_y_delta, grounded.foot_l_y_delta);
  EXPECT_GT(airborne.hand_r_y_delta, grounded.hand_r_y_delta);
}

TEST(AnimationCoreAmbientPoseManifest, PlantFlagRaisesAndPointsTheSword) {

  auto const raised = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::PlantFlag,
      .phase = 0.48F,
  });
  EXPECT_GT(raised.hand_r_y_delta, 0.45F) << "sword arm should be driven high";
  EXPECT_GT(raised.elbow_r_y_delta, 0.20F);
  EXPECT_GT(raised.shoulder_r_y_delta, 0.0F);

  auto const pointing = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::PlantFlag,
      .phase = 0.82F,
  });
  EXPECT_GT(pointing.hand_r_z_delta, 0.30F) << "the point should reach forward";
  EXPECT_GT(pointing.hand_r_z_delta, raised.hand_r_z_delta);
  EXPECT_GT(pointing.head_z_delta, raised.head_z_delta)
      << "head follows the sword so the point reads as an order";
  EXPECT_GT(pointing.foot_r_z_delta, 0.0F) << "weight steps into the point";

  EXPECT_LT(pointing.hand_l_z_delta, 0.0F);
  EXPECT_LT(pointing.hand_l_x_delta, 0.0F);

  auto const planted = Animation::resolve_humanoid_ambient_pose({
      .type = Animation::HumanoidAmbientIdle::PlantFlag,
      .phase = 0.91F,
  });
  EXPECT_LT(planted.hand_r_y_delta, pointing.hand_r_y_delta);
  EXPECT_LT(planted.pelvis_y_delta, 0.0F);
}

TEST(AnimationCoreMountedPoseManifest, IdleRestOwnsMountedHandTargets) {
  auto const sample = Animation::resolve_mounted_rider_hand_pose({
      .kind = Animation::MountedRiderHandPoseKind::IdleRest,
  });

  EXPECT_TRUE(sample.left.active);
  EXPECT_TRUE(sample.right.active);
  EXPECT_FALSE(sample.left.uses_rein);
  EXPECT_EQ(sample.left.anchor, Animation::MountedHandAnchor::Seat);
  EXPECT_FLOAT_EQ(sample.left.offset.forward, 0.12F);
  EXPECT_FLOAT_EQ(sample.left.offset.right, -0.14F);
  EXPECT_FLOAT_EQ(sample.right.offset.right, 0.14F);
  EXPECT_FLOAT_EQ(sample.left.elbow.y_bias, -0.05F);
  EXPECT_STREQ(sample.debug_label, "riding_idle");
}

TEST(AnimationCoreMountedPoseManifest, ReinHoldClampsControlsAndOwnsElbowProfile) {
  auto const sample = Animation::resolve_mounted_rider_hand_pose({
      .kind = Animation::MountedRiderHandPoseKind::ReinHold,
      .left_rein_slack = -0.50F,
      .right_rein_slack = 1.50F,
      .left_rein_tension = 1.25F,
      .right_rein_tension = -0.25F,
  });

  EXPECT_TRUE(sample.left.uses_rein);
  EXPECT_TRUE(sample.right.uses_rein);
  EXPECT_FLOAT_EQ(sample.left.rein_slack, 0.0F);
  EXPECT_FLOAT_EQ(sample.right.rein_slack, 1.0F);
  EXPECT_FLOAT_EQ(sample.left.rein_tension, 1.0F);
  EXPECT_FLOAT_EQ(sample.right.rein_tension, 0.0F);
  EXPECT_FLOAT_EQ(sample.left.elbow.along_frac, 0.45F);
  EXPECT_FLOAT_EQ(sample.left.elbow.lateral_offset, 0.12F);
  EXPECT_FLOAT_EQ(sample.left.elbow.y_bias, -0.08F);
}

TEST(AnimationCoreMountedPoseManifest, StowedShieldAndSwordIdleScaleFromMountDims) {
  auto const shield = Animation::resolve_mounted_rider_hand_pose({
      .kind = Animation::MountedRiderHandPoseKind::ShieldStowed,
      .body_length = 2.0F,
      .body_width = 0.60F,
      .saddle_thickness = 0.20F,
  });
  EXPECT_TRUE(shield.left.active);
  EXPECT_FALSE(shield.right.active);
  EXPECT_EQ(shield.left.anchor, Animation::MountedHandAnchor::Seat);
  EXPECT_FLOAT_EQ(shield.left.offset.forward, -0.10F);
  EXPECT_FLOAT_EQ(shield.left.offset.right, -0.33F);
  EXPECT_FLOAT_EQ(shield.left.offset.up, 0.10F);
  EXPECT_FLOAT_EQ(shield.left.elbow.along_frac, 0.42F);

  auto const sword = Animation::resolve_mounted_rider_hand_pose({
      .kind = Animation::MountedRiderHandPoseKind::SwordIdle,
      .body_length = 2.0F,
      .body_width = 0.60F,
      .body_height = 1.20F,
      .saddle_thickness = 0.20F,
  });
  EXPECT_FALSE(sword.left.active);
  EXPECT_TRUE(sword.right.active);
  EXPECT_EQ(sword.right.anchor, Animation::MountedHandAnchor::RightShoulder);
  EXPECT_FLOAT_EQ(sword.right.offset.forward, 0.44F);
  EXPECT_FLOAT_EQ(sword.right.offset.right, 0.54F);
  EXPECT_FLOAT_EQ(sword.right.offset.up, 0.092F);
  EXPECT_FLOAT_EQ(sword.right.elbow.lateral_offset, 0.24F);
}

TEST(AnimationCoreMountedPoseManifest, PosePlanOwnsSeatBiasAndReinClaims) {
  auto const forward = Animation::resolve_mounted_rider_pose_plan({
      .seat_pose = Animation::MountedSeatPoseKind::Forward,
      .forward_bias = 0.10F,
  });
  EXPECT_FLOAT_EQ(forward.forward_bias, 0.45F);
  EXPECT_TRUE(forward.apply_left_rein);
  EXPECT_TRUE(forward.apply_right_rein);

  auto const defensive = Animation::resolve_mounted_rider_pose_plan({
      .seat_pose = Animation::MountedSeatPoseKind::Defensive,
      .forward_bias = 0.10F,
  });
  EXPECT_FLOAT_EQ(defensive.forward_bias, -0.10F);

  auto const spear = Animation::resolve_mounted_rider_pose_plan({
      .weapon_pose = Animation::MountedWeaponPoseKind::SpearThrust,
  });
  EXPECT_TRUE(spear.weapon_claims_left_hand);
  EXPECT_TRUE(spear.weapon_claims_right_hand);
  EXPECT_FALSE(spear.apply_left_rein);
  EXPECT_FALSE(spear.apply_right_rein);
}

TEST(AnimationCoreMountedPoseManifest, PosePlanKeepsShieldHandForSwordStrike) {
  auto const sword_and_shield = Animation::resolve_mounted_rider_pose_plan({
      .weapon_pose = Animation::MountedWeaponPoseKind::SwordStrike,
      .shield_pose = Animation::MountedShieldPoseKind::Guard,
  });

  EXPECT_TRUE(sword_and_shield.shield_claims_left_hand);
  EXPECT_TRUE(sword_and_shield.weapon_claims_right_hand);
  EXPECT_FALSE(sword_and_shield.weapon_claims_left_hand);
  EXPECT_FALSE(sword_and_shield.apply_left_rein);
  EXPECT_FALSE(sword_and_shield.apply_right_rein);
  EXPECT_TRUE(sword_and_shield.sword_strike_keeps_left_hand);

  auto const sword_only = Animation::resolve_mounted_rider_pose_plan({
      .weapon_pose = Animation::MountedWeaponPoseKind::SwordStrike,
  });
  EXPECT_TRUE(sword_only.apply_left_rein);
  EXPECT_FALSE(sword_only.apply_right_rein);
  EXPECT_FALSE(sword_only.sword_strike_keeps_left_hand);
}

TEST(AnimationCoreAttackPoseManifest, MountedSpearThrustCouchesBeforeStrike) {
  auto const sample = Animation::resolve_mounted_spear_thrust_pose({
      .attack_phase = 0.10F,
  });

  EXPECT_LT(sample.right_hand.forward, 0.12F);
  EXPECT_GT(sample.right_hand.right, 0.20F)
      << "the spear hand rides on the horse's right side, clear of its neck";
  EXPECT_LT(sample.left_hand.right, 0.0F) << "the left hand stays on the reins";
  EXPECT_GT(sample.spear_direction.forward, 0.9F);
  EXPECT_GT(sample.torso_compression, 0.0F);
  EXPECT_GT(sample.forward_lean, 0.0F);
  EXPECT_STREQ(sample.debug_label, "spear_couch");
}

TEST(AnimationCoreAttackPoseManifest, MountedSpearThrustDrivesForwardAtImpact) {
  auto const sample = Animation::resolve_mounted_spear_thrust_pose({
      .attack_phase = 0.55F,
  });

  EXPECT_GT(sample.right_hand.forward, 0.46F);
  EXPECT_LT(sample.right_hand.forward, 0.53F);
  EXPECT_GT(sample.right_hand.right, 0.15F);
  EXPECT_LT(sample.right_hand.up, 0.05F);
  EXPECT_LT(sample.spear_direction.up, -0.25F) << "the point drives down at infantry";
  EXPECT_GT(sample.spear_direction.right, 0.0F) << "the shaft must clear the horse";
  EXPECT_FLOAT_EQ(sample.forward_lean, 0.14F);
  EXPECT_FLOAT_EQ(sample.torso_twist, 0.05F);
  EXPECT_FLOAT_EQ(sample.shoulder_drop, 0.04F);
  EXPECT_FLOAT_EQ(sample.head_forward_tilt, 0.30F);
  EXPECT_STREQ(sample.debug_label, "spear_extend");
}

TEST(AnimationCoreAttackPoseManifest, MountedSpearPiercesForwardAndDownWithoutSweep) {
  auto const couch = Animation::resolve_mounted_spear_thrust_pose({
      .attack_phase = 0.25F,
  });
  auto const pierce = Animation::resolve_mounted_spear_thrust_pose({
      .attack_phase = 0.60F,
  });

  EXPECT_GT(pierce.right_hand.forward, couch.right_hand.forward + 0.38F);
  EXPECT_LT(pierce.right_hand.up, couch.right_hand.up - 0.08F);
  EXPECT_LT(std::abs(pierce.right_hand.right - couch.right_hand.right), 0.10F);
  EXPECT_LT(pierce.spear_direction.up, couch.spear_direction.up - 0.2F);
  EXPECT_LT(std::abs(pierce.spear_direction.right - couch.spear_direction.right),
            0.10F);
}

TEST(AnimationCoreAttackPoseManifest, MountedSpearThrustRecoversToGuard) {
  auto const recovered = Animation::resolve_mounted_spear_thrust_pose({
      .attack_phase = 1.0F,
  });
  auto const start = Animation::resolve_mounted_spear_thrust_pose({
      .attack_phase = 0.0F,
  });

  EXPECT_FLOAT_EQ(recovered.right_hand.forward, start.right_hand.forward);
  EXPECT_FLOAT_EQ(recovered.right_hand.right, start.right_hand.right);
  EXPECT_FLOAT_EQ(recovered.right_hand.up, start.right_hand.up);
  EXPECT_FLOAT_EQ(recovered.spear_direction.up, start.spear_direction.up);
  EXPECT_NEAR(recovered.forward_lean, 0.0F, 0.0001F);
  EXPECT_NEAR(recovered.torso_twist, 0.0F, 0.0001F);
  EXPECT_NEAR(recovered.shoulder_drop, 0.0F, 0.0001F);
  EXPECT_FLOAT_EQ(recovered.head_forward_tilt, 0.0F);
  EXPECT_STREQ(recovered.debug_label, "spear_recover");
}

TEST(AnimationCoreAttackPoseManifest, MountedSwordStrikeChambers) {
  auto const sample = Animation::resolve_mounted_sword_strike_pose({
      .attack_phase = 0.11F,
  });

  EXPECT_NEAR(sample.right_hand.forward, 0.095F, 0.0001F);
  EXPECT_NEAR(sample.right_hand.right, 0.29F, 0.0001F);
  EXPECT_NEAR(sample.right_hand.up, 0.28F, 0.0001F);
  EXPECT_NEAR(sample.torso_twist, -0.025F, 0.0001F);
  EXPECT_NEAR(sample.torso_commit, -0.01F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_dip, 0.02F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.left_hand_up_offset, -0.02F);
  EXPECT_STREQ(sample.debug_label, "sword_chamber");
}

TEST(AnimationCoreAttackPoseManifest, MountedSwordStrikeCommitsBodyAtImpact) {
  auto const sample = Animation::resolve_mounted_sword_strike_pose({
      .attack_phase = 0.55F,
  });

  EXPECT_NEAR(sample.right_hand.forward, 0.27F, 0.0001F);
  EXPECT_NEAR(sample.right_hand.right, 0.48F, 0.0001F);
  EXPECT_NEAR(sample.right_hand.up, 0.35F, 0.0001F);
  EXPECT_NEAR(sample.torso_twist, 0.035F, 0.0001F);
  EXPECT_NEAR(sample.side_lean, 0.055F, 0.0001F);
  EXPECT_NEAR(sample.forward_lean, 0.06F, 0.0001F);
  EXPECT_NEAR(sample.torso_commit, 0.10F, 0.0001F);
  EXPECT_NEAR(sample.counter_lift, 0.05F, 0.0001F);
  EXPECT_NEAR(sample.left_hand_up_offset, -0.045F, 0.0001F);
  // The head is already tracking the cut while the arm is halfway through.
  EXPECT_NEAR(sample.head_forward_tilt, 0.33831F, 0.0001F);
  EXPECT_NEAR(sample.head_side_tilt, 0.12464F, 0.0001F);
  EXPECT_STREQ(sample.debug_label, "sword_strike");
}

TEST(AnimationCoreAttackPoseManifest, MountedSwordStrikeRecoversToRest) {
  auto const sample = Animation::resolve_mounted_sword_strike_pose({
      .attack_phase = 1.0F,
  });

  EXPECT_FLOAT_EQ(sample.right_hand.forward, 0.08F);
  EXPECT_FLOAT_EQ(sample.right_hand.right, 0.24F);
  EXPECT_FLOAT_EQ(sample.right_hand.up, 0.12F);
  EXPECT_NEAR(sample.torso_twist, 0.0F, 0.0001F);
  EXPECT_NEAR(sample.side_lean, 0.0F, 0.0001F);
  EXPECT_NEAR(sample.forward_lean, 0.0F, 0.0001F);
  EXPECT_NEAR(sample.torso_commit, 0.0F, 0.0001F);
  EXPECT_NEAR(sample.counter_lift, 0.0F, 0.0001F);
  EXPECT_NEAR(sample.shoulder_dip, 0.0F, 0.0001F);
  EXPECT_FLOAT_EQ(sample.left_hand_up_offset, -0.02F);
  EXPECT_STREQ(sample.debug_label, "sword_recover");
}

TEST(AnimationCoreAttackPoseManifest, MountedSpearGuardExposesGripTargets) {
  auto const overhand = Animation::resolve_mounted_spear_guard_pose({
      .grip = Animation::MountedSpearGuardGrip::Overhand,
  });
  auto const couched = Animation::resolve_mounted_spear_guard_pose({
      .grip = Animation::MountedSpearGuardGrip::Couched,
  });
  auto const two_handed = Animation::resolve_mounted_spear_guard_pose({
      .grip = Animation::MountedSpearGuardGrip::TwoHanded,
  });

  EXPECT_TRUE(overhand.left_hand_uses_rein);
  EXPECT_FLOAT_EQ(overhand.right_hand.up, 0.55F);
  EXPECT_FLOAT_EQ(overhand.left_rein_slack, 0.30F);
  EXPECT_FLOAT_EQ(couched.right_hand.forward, -0.10F);
  EXPECT_FLOAT_EQ(couched.left_rein_tension, 0.20F);
  EXPECT_FALSE(two_handed.left_hand_uses_rein);
  EXPECT_GT(two_handed.left_hand.forward, two_handed.right_hand.forward)
      << "the leading hand sits ahead on the shaft, not beside the rear hand";
  EXPECT_STREQ(two_handed.debug_label, "spear_guard_pose");

  auto const upright = Animation::resolve_mounted_spear_guard_pose({
      .grip = Animation::MountedSpearGuardGrip::Upright,
  });
  EXPECT_TRUE(upright.left_hand_uses_rein);
  EXPECT_GT(upright.spear_direction.up, 0.9F) << "a resting rider shoulders the spear";
  EXPECT_GT(upright.right_hand.right, 0.20F);
  for (auto const& grip : {overhand, couched, two_handed, upright}) {
    EXPECT_GT(grip.spear_direction.forward, 0.0F) << "the point never trails";
  }
}

TEST(AnimationCoreAttackPoseManifest, MountedBowDrawOwnsDrawHandCurve) {
  auto const prepare = Animation::resolve_mounted_bow_draw_pose({
      .draw_phase = 0.15F,
  });
  auto const hold = Animation::resolve_mounted_bow_draw_pose({
      .draw_phase = 0.50F,
  });
  auto const recover = Animation::resolve_mounted_bow_draw_pose({
      .draw_phase = 1.0F,
  });

  auto const ready = Animation::resolve_mounted_bow_draw_pose({0.0F});
  EXPECT_LT(hold.bow_up.x, -0.4F);
  EXPECT_GT(hold.bow_up.y, 0.8F);
  EXPECT_GT(hold.right_hand.z, 0.60F);
  EXPECT_LT(hold.string_fingers.z, 0.05F);
  EXPECT_LT(hold.string_fingers.x, 0.0F);
  EXPECT_GT(prepare.string_fingers.z, hold.string_fingers.z + 0.30F);
  EXPECT_FLOAT_EQ(recover.string_fingers.z, ready.string_fingers.z);
  EXPECT_FLOAT_EQ(recover.right_hand.y, ready.right_hand.y);
  EXPECT_FLOAT_EQ(recover.shoulder_turn, ready.shoulder_turn);
}

TEST(AnimationCoreAttackPoseManifest, MountedWeaponCurvesStayContinuousAndSeated) {
  auto distance = [](Animation::MountedSeatOffset const& a,
                     Animation::MountedSeatOffset const& b) {
    float const forward = a.forward - b.forward;
    float const right = a.right - b.right;
    float const up = a.up - b.up;
    return std::sqrt(forward * forward + right * right + up * up);
  };

  auto hand_distance = [](Animation::PoseVec3 a, Animation::PoseVec3 b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
  };
  auto previous_sword = Animation::resolve_mounted_sword_strike_pose({0.0F});
  auto previous_spear = Animation::resolve_mounted_spear_thrust_pose({0.0F});
  auto previous_bow = Animation::resolve_mounted_bow_draw_pose({0.0F});
  for (int frame = 1; frame <= 100; ++frame) {
    float const phase = static_cast<float>(frame) / 100.0F;
    auto const sword = Animation::resolve_mounted_sword_strike_pose({phase});
    auto const spear = Animation::resolve_mounted_spear_thrust_pose({phase});
    auto const bow = Animation::resolve_mounted_bow_draw_pose({phase});

    EXPECT_LT(distance(previous_sword.right_hand, sword.right_hand), 0.08F)
        << "sword phase=" << phase;
    EXPECT_LT(distance(previous_spear.right_hand, spear.right_hand), 0.08F)
        << "spear phase=" << phase;
    EXPECT_LT(hand_distance(previous_bow.string_fingers, bow.string_fingers), 0.055F)
        << "string phase=" << phase;
    EXPECT_LT(hand_distance(previous_bow.right_hand, bow.right_hand), 0.035F)
        << "bow phase=" << phase;
    EXPECT_GT(sword.right_hand.up, 0.05F) << "sword phase=" << phase;
    EXPECT_LT(spear.right_hand.forward, 0.80F) << "spear phase=" << phase;
    EXPECT_GT(bow.string_fingers.y, -0.15F) << "bow phase=" << phase;
    EXPECT_GT(bow.right_hand.y, -0.15F) << "bow phase=" << phase;

    previous_sword = sword;
    previous_spear = spear;
    previous_bow = bow;
  }
}

TEST(AnimationCoreAttackPoseManifest, MountedShieldDefenseOwnsRaisedAndRestPose) {
  auto const rest = Animation::resolve_mounted_shield_defense_pose({
      .raised = false,
  });
  auto const raised = Animation::resolve_mounted_shield_defense_pose({
      .raised = true,
  });

  EXPECT_FLOAT_EQ(rest.left_hand.forward, 0.16F);
  EXPECT_FLOAT_EQ(rest.left_hand.right, -0.27F);
  EXPECT_FLOAT_EQ(rest.right_rein_slack, 0.30F);
  EXPECT_FLOAT_EQ(rest.right_rein_tension, 0.25F);
  EXPECT_GT(raised.left_hand.up, rest.left_hand.up + 0.10F);
  EXPECT_GT(raised.left_hand.forward, rest.left_hand.forward);
  EXPECT_LT(raised.left_hand.right, rest.left_hand.right);
  EXPECT_FLOAT_EQ(raised.right_rein_slack, 0.15F);
  EXPECT_FLOAT_EQ(raised.right_rein_tension, 0.45F);
  EXPECT_STREQ(raised.debug_label, "shield_defense");
}

TEST(AnimationCoreLocomotionManifest, BasePoseOwnsProportionsAndSeededAsymmetry) {
  Animation::HumanoidBasePoseInputs inputs{};
  inputs.seed = 0U;
  inputs.height_scale = 1.0F;
  inputs.bulk_scale = 1.20F;
  inputs.stance_width = 1.10F;
  inputs.posture_slump = 0.05F;
  inputs.shoulder_tilt = 0.02F;
  inputs.proportions = {
      .chest_y = 1.10F,
      .ground_y = 0.0F,
      .head_center_y = 1.60F,
      .head_radius = 0.10F,
      .neck_base_y = 1.45F,
      .shoulder_y = 1.35F,
      .shoulder_width = 0.50F,
      .waist_y = 0.80F,
      .foot_y_offset_default = 0.02F,
  };

  auto const first = Animation::resolve_humanoid_base_pose(inputs);
  auto const second = Animation::resolve_humanoid_base_pose(inputs);
  inputs.seed = 1U;
  auto const other_seed = Animation::resolve_humanoid_base_pose(inputs);

  EXPECT_FLOAT_EQ(first.head_radius, 0.10F);
  EXPECT_FLOAT_EQ(first.head_pos.y, 1.60F);
  EXPECT_FLOAT_EQ(first.head_pos.z, 0.014775F);
  EXPECT_FLOAT_EQ(first.neck_base.z, 0.012675F);
  EXPECT_FLOAT_EQ(first.shoulder_l.x, -0.255F);
  EXPECT_FLOAT_EQ(first.shoulder_l.y, 1.37F);
  EXPECT_FLOAT_EQ(first.shoulder_l.z, 0.0255F);
  EXPECT_FLOAT_EQ(first.shoulder_r.x, 0.255F);
  EXPECT_FLOAT_EQ(first.shoulder_r.y, 1.33F);
  EXPECT_FLOAT_EQ(first.pelvis.y, 0.782F);
  EXPECT_FLOAT_EQ(first.pelvis.z, -0.010F);
  EXPECT_FLOAT_EQ(first.foot_y_offset, 0.02F);
  EXPECT_NEAR(first.foot_l.x + first.foot_r.x, 0.0F, 0.000001F);
  EXPECT_NEAR(first.foot_l.z + first.foot_r.z, 0.0F, 0.000001F);
  EXPECT_FLOAT_EQ(first.foot_l.x, second.foot_l.x);
  EXPECT_FLOAT_EQ(first.hand_l.x, second.hand_l.x);
  EXPECT_NE(first.foot_l.z, other_seed.foot_l.z);
  EXPECT_NE(first.hand_l.x, other_seed.hand_l.x);
}

TEST(AnimationCoreLocomotionManifest, LocomotionPoseIsInactiveForIdle) {
  auto const sample = Animation::resolve_humanoid_locomotion_pose({
      .state = Animation::HumanoidMotionState::Idle,
      .base_foot_l = {-0.2F, 0.02F, 0.02F},
      .base_foot_r = {0.2F, 0.02F, -0.02F},
  });

  EXPECT_FALSE(sample.active);
  EXPECT_FLOAT_EQ(sample.pelvis_delta.x, 0.0F);
  EXPECT_FLOAT_EQ(sample.hand_l_delta.z, 0.0F);
}

TEST(AnimationCoreLocomotionManifest, LocomotionPoseOwnsWalkCycleDeltas) {
  Animation::HumanoidLocomotionPoseInputs inputs{};
  inputs.state = Animation::HumanoidMotionState::Walk;
  inputs.normalized_speed = 1.0F;
  inputs.cycle_phase = 0.25F;
  inputs.stride_distance = 2.35F * Animation::humanoid_walk_cycle_time_for_speed(2.35F);
  inputs.locomotion_blend = 1.0F;
  inputs.walk_speed_multiplier = 1.0F;
  inputs.stance_width = 1.0F;
  inputs.arm_swing_amplitude = 1.0F;
  inputs.reference_walk_speed = 2.35F;
  inputs.reference_run_speed = 5.10F;
  inputs.ground_y = 0.0F;
  inputs.foot_y_offset = 0.02F;
  inputs.base_foot_l = {-0.20F, 0.02F, 0.02F};
  inputs.base_foot_r = {0.20F, 0.02F, -0.02F};

  auto const first = Animation::resolve_humanoid_locomotion_pose(inputs);
  auto const second = Animation::resolve_humanoid_locomotion_pose(inputs);

  EXPECT_TRUE(first.active);
  EXPECT_FLOAT_EQ(first.foot_l.x, second.foot_l.x);
  EXPECT_FLOAT_EQ(first.foot_l.z, second.foot_l.z);
  EXPECT_NE(first.foot_l.z, inputs.base_foot_l.z);
  EXPECT_NE(first.foot_r.z, inputs.base_foot_r.z);
  EXPECT_GT(first.pelvis_delta.y, 0.0F);
  EXPECT_NE(first.shoulder_l_delta.z, 0.0F);
  EXPECT_NE(first.hand_l_delta.z, 0.0F);

  float const swing_l = first.hand_l_delta.z - first.shoulder_l_delta.z;
  float const swing_r = first.hand_r_delta.z - first.shoulder_r_delta.z;
  EXPECT_LT(swing_l * swing_r, 0.0F);
  EXPECT_GT(std::abs(swing_l), std::abs(swing_r));
}

TEST(AnimationCoreLocomotionManifest, LocomotionPoseRunDrivesBodyFurtherForward) {
  Animation::HumanoidLocomotionPoseInputs walk{};
  walk.state = Animation::HumanoidMotionState::Walk;
  walk.normalized_speed = 1.0F;
  walk.cycle_phase = 0.25F;
  walk.locomotion_blend = 1.0F;
  walk.walk_speed_multiplier = 1.0F;
  walk.stance_width = 1.0F;
  walk.arm_swing_amplitude = 1.0F;
  walk.reference_walk_speed = 2.35F;
  walk.reference_run_speed = 5.10F;
  walk.ground_y = 0.0F;
  walk.foot_y_offset = 0.02F;
  walk.base_foot_l = {-0.20F, 0.02F, 0.02F};
  walk.base_foot_r = {0.20F, 0.02F, -0.02F};

  auto run = walk;
  run.state = Animation::HumanoidMotionState::Run;
  run.run_blend = 1.0F;

  auto const walk_pose = Animation::resolve_humanoid_locomotion_pose(walk);
  auto const run_pose = Animation::resolve_humanoid_locomotion_pose(run);

  EXPECT_TRUE(walk_pose.active);
  EXPECT_TRUE(run_pose.active);
  EXPECT_GT(run_pose.pelvis_delta.z, walk_pose.pelvis_delta.z);
  EXPECT_GT(run_pose.shoulder_l_delta.z, walk_pose.shoulder_l_delta.z);
  EXPECT_GT(std::abs(run_pose.hand_l_delta.z), std::abs(walk_pose.hand_l_delta.z));
}

TEST(AnimationCoreLocomotionManifest, LocomotionVariationKeepsIdleTuningStable) {
  auto const sample = Animation::resolve_humanoid_locomotion_variation({
      .has_locomotion = false,
      .running = false,
      .walk_speed_multiplier = 1.10F,
      .arm_swing_amplitude = 0.90F,
      .stance_width = 1.20F,
      .posture_slump = 0.04F,
  });

  EXPECT_FLOAT_EQ(sample.walk_speed_multiplier, 1.10F);
  EXPECT_FLOAT_EQ(sample.arm_swing_amplitude, 0.90F);
  EXPECT_FLOAT_EQ(sample.stance_width, 1.20F);
  EXPECT_FLOAT_EQ(sample.posture_slump, 0.04F);
}

TEST(AnimationCoreLocomotionManifest, LocomotionVariationOwnsWalkAndRunTuning) {
  auto const walk = Animation::resolve_humanoid_locomotion_variation({
      .has_locomotion = true,
      .running = false,
      .walk_speed_multiplier = 1.10F,
      .arm_swing_amplitude = 0.90F,
      .stance_width = 1.20F,
      .posture_slump = 0.04F,
  });
  EXPECT_NEAR(walk.walk_speed_multiplier, 1.10F * 1.05F, 1.0e-6F);
  EXPECT_FLOAT_EQ(walk.arm_swing_amplitude, 0.90F);
  EXPECT_FLOAT_EQ(walk.stance_width, 1.20F);
  EXPECT_FLOAT_EQ(walk.posture_slump, 0.04F);

  auto const run = Animation::resolve_humanoid_locomotion_variation({
      .has_locomotion = true,
      .running = true,
      .walk_speed_multiplier = 1.10F,
      .arm_swing_amplitude = 0.90F,
      .stance_width = 1.20F,
      .posture_slump = 0.15F,
  });
  EXPECT_NEAR(run.walk_speed_multiplier, 1.10F * 1.25F, 1.0e-6F);
  EXPECT_NEAR(run.arm_swing_amplitude, 0.90F * 1.12F, 1.0e-6F);
  EXPECT_NEAR(run.stance_width, 1.20F * 0.96F, 1.0e-6F);
  EXPECT_FLOAT_EQ(run.posture_slump, 0.16F);
}

namespace {

auto step_locomotion(Animation::HumanoidLocomotionInputs inputs,
                     float entity_forward_x,
                     float entity_forward_z,
                     float direction_x,
                     float direction_z,
                     int frames,
                     float delta_time) -> Animation::HumanoidLocomotionSample {
  inputs.entity_forward_x = entity_forward_x;
  inputs.entity_forward_z = entity_forward_z;
  inputs.locomotion_direction_x = direction_x;
  inputs.locomotion_direction_z = direction_z;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;

  Animation::HumanoidLocomotionSample sample{};
  for (int frame = 0; frame < frames; ++frame) {
    inputs.sample_time += delta_time;
    sample = Animation::resolve_humanoid_locomotion_sample(inputs);
    inputs.previous = sample.persistent;
  }
  return sample;
}

auto walking_inputs() -> Animation::HumanoidLocomotionInputs {
  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.speed = 2.2F;
  inputs.sample_time = 0.0F;
  return inputs;
}

} // namespace

TEST(AnimationCoreLocomotionManifest, WalkingForwardRunsTheStepCycleForward) {
  auto const sample =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, 0.0F, 1.0F, 40, 1.0F / 60.0F);

  EXPECT_FALSE(sample.reverse_gait);
  EXPECT_NEAR(sample.travel_alignment, 1.0F, 0.05F);
}

TEST(AnimationCoreLocomotionManifest, BackingUpReversesTheStepCycle) {
  auto const sample =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, 0.0F, -1.0F, 40, 1.0F / 60.0F);

  EXPECT_TRUE(sample.reverse_gait);
  EXPECT_NEAR(sample.travel_alignment, -1.0F, 0.05F);

  auto inputs = walking_inputs();
  inputs.entity_forward_x = 0.0F;
  inputs.entity_forward_z = 1.0F;
  inputs.locomotion_direction_x = 0.0F;
  inputs.locomotion_direction_z = -1.0F;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  inputs.previous = sample.persistent;
  inputs.sample_time = sample.persistent.last_sample_time + (1.0F / 60.0F);

  auto const next = Animation::resolve_humanoid_locomotion_sample(inputs);
  float delta = next.cycle_phase - sample.cycle_phase;
  if (delta > 0.5F) {
    delta -= 1.0F;
  } else if (delta < -0.5F) {
    delta += 1.0F;
  }
  EXPECT_LT(delta, 0.0F);
}

TEST(AnimationCoreLocomotionManifest, StrafingKeepsTheForwardStepCycle) {
  auto const sample =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, 1.0F, 0.0F, 40, 1.0F / 60.0F);

  EXPECT_FALSE(sample.reverse_gait);
  EXPECT_NEAR(sample.travel_alignment, 0.0F, 0.10F);
  EXPECT_NEAR(sample.turn_amount, 1.0F, 0.10F)
      << "travel straight along the body's own X axis is a full lateral share";
}

TEST(AnimationCoreLocomotionManifest, TheLateralShareIsSignedAgainstTheBodyAxis) {

  auto const one_way =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, 1.0F, 0.0F, 40, 1.0F / 60.0F);
  auto const other_way =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, -1.0F, 0.0F, 40, 1.0F / 60.0F);

  EXPECT_GT(one_way.turn_amount, 0.9F);
  EXPECT_LT(other_way.turn_amount, -0.9F);
  EXPECT_NEAR(one_way.travel_alignment, 0.0F, 0.10F);
  EXPECT_NEAR(other_way.travel_alignment, 0.0F, 0.10F);
}

namespace {

struct FootTrack {
  float x_span{0.0F};
  float z_span{0.0F};
  float closest_approach{1.0F};
};

auto walk_one_cycle(float travel_alignment, float lateral_share) -> FootTrack {
  Animation::HumanoidLocomotionPoseInputs pose{};
  pose.state = Animation::HumanoidMotionState::Walk;
  pose.normalized_speed = 1.0F;
  pose.stride_distance = 1.4F;
  pose.locomotion_blend = 1.0F;
  pose.travel_alignment = travel_alignment;
  pose.travel_lateral = lateral_share;
  pose.base_foot_l = {-0.09F, 0.0F, 0.018F};
  pose.base_foot_r = {0.09F, 0.0F, -0.018F};

  FootTrack track;
  float min_x = 0.0F;
  float max_x = 0.0F;
  float min_z = 0.0F;
  float max_z = 0.0F;
  bool seeded = false;
  constexpr int k_samples = 64;
  for (int sample = 0; sample < k_samples; ++sample) {
    pose.cycle_phase = static_cast<float>(sample) / static_cast<float>(k_samples);
    auto const result = Animation::resolve_humanoid_locomotion_pose(pose);
    if (!result.active) {
      continue;
    }
    for (auto const& foot : {result.foot_l, result.foot_r}) {
      if (!seeded) {
        min_x = max_x = foot.x;
        min_z = max_z = foot.z;
        seeded = true;
        continue;
      }
      min_x = std::min(min_x, foot.x);
      max_x = std::max(max_x, foot.x);
      min_z = std::min(min_z, foot.z);
      max_z = std::max(max_z, foot.z);
    }
    track.closest_approach = std::min(track.closest_approach,
                                      std::hypot(result.foot_r.x - result.foot_l.x,
                                                 result.foot_r.z - result.foot_l.z));
  }
  track.x_span = max_x - min_x;
  track.z_span = max_z - min_z;
  return track;
}

} // namespace

TEST(AnimationCoreLocomotionManifest, SideTravelStepsSidewaysInsteadOfForwards) {
  auto const forward = walk_one_cycle(1.0F, 0.0F);
  auto const sideways = walk_one_cycle(0.0F, 1.0F);

  ASSERT_GT(forward.z_span, 0.4F) << "the forward reference has to take real steps";
  EXPECT_LT(sideways.z_span, forward.z_span * 0.25F)
      << "side travel still swings the feet fore and aft by " << sideways.z_span
      << " m against " << forward.z_span << " m walking forward";
  EXPECT_GT(sideways.x_span, forward.z_span * 0.5F)
      << "side travel has to put the stride on the sideways axis: " << sideways.x_span
      << " m";
}

TEST(AnimationCoreLocomotionManifest, SideSteppingFeetPassOnTracksOfTheirOwn) {
  auto const sideways = walk_one_cycle(0.0F, 1.0F);
  auto const other_way = walk_one_cycle(0.0F, -1.0F);

  EXPECT_GT(sideways.closest_approach, 0.07F)
      << "the swinging foot passed through the planted one, closest approach "
      << sideways.closest_approach << " m";
  EXPECT_GT(other_way.closest_approach, 0.07F)
      << "the swinging foot passed through the planted one, closest approach "
      << other_way.closest_approach << " m";
}

TEST(AnimationCoreLocomotionManifest, DiagonalTravelStepsOnBothAxes) {
  constexpr float k_diagonal = 0.70710678F;
  auto const diagonal = walk_one_cycle(k_diagonal, k_diagonal);

  EXPECT_GT(diagonal.z_span, 0.2F) << "a diagonal step still travels forward";
  EXPECT_GT(diagonal.x_span, 0.2F) << "a diagonal step also travels sideways";
}

TEST(AnimationCoreLocomotionManifest, ReverseGaitHoldsThroughASidewaysDrift) {
  auto backing =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, 0.0F, -1.0F, 40, 1.0F / 60.0F);
  ASSERT_TRUE(backing.reverse_gait);

  auto inputs = walking_inputs();
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  inputs.previous = backing.persistent;
  inputs.sample_time = backing.persistent.last_sample_time;
  inputs.entity_forward_x = 0.0F;
  inputs.entity_forward_z = 1.0F;

  auto const drifting =
      step_locomotion(inputs, 0.0F, 1.0F, 0.7F, -0.7F, 20, 1.0F / 60.0F);
  EXPECT_TRUE(drifting.reverse_gait);
}

TEST(AnimationCoreLocomotionManifest, BackwardStepsAreShorterThanForwardSteps) {
  Animation::HumanoidLocomotionPoseInputs pose{};
  pose.state = Animation::HumanoidMotionState::Walk;
  pose.normalized_speed = 1.0F;
  pose.cycle_phase = 0.25F;
  pose.stride_distance = 1.4F;
  pose.locomotion_blend = 1.0F;
  pose.travel_alignment = 1.0F;

  auto const forward = Animation::resolve_humanoid_locomotion_pose(pose);
  pose.travel_alignment = -1.0F;
  auto const backward = Animation::resolve_humanoid_locomotion_pose(pose);

  ASSERT_TRUE(forward.active);
  ASSERT_TRUE(backward.active);
  EXPECT_LT(std::abs(backward.foot_l.z), std::abs(forward.foot_l.z));
}

TEST(AnimationCoreLocomotionManifest, RunSampleIsDeterministic) {
  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Run;
  inputs.motion_state = Animation::HumanoidMotionState::Run;
  inputs.speed = 4.8F;
  inputs.locomotion_direction_z = 1.0F;
  inputs.sample_time = 1.5F;
  inputs.phase_offset = 0.125F;
  inputs.tuning.walk_speed_multiplier = 1.10F;

  auto const first = Animation::resolve_humanoid_locomotion_sample(inputs);
  auto const second = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_EQ(first.state, Animation::HumanoidMotionState::Run);
  EXPECT_EQ(first.state, second.state);
  EXPECT_FLOAT_EQ(first.cycle_time, second.cycle_time);
  EXPECT_FLOAT_EQ(first.cycle_phase, second.cycle_phase);
  EXPECT_FLOAT_EQ(first.normalized_speed, second.normalized_speed);
  EXPECT_FLOAT_EQ(first.stride_distance, second.stride_distance);
  EXPECT_GT(first.cycle_time, 0.0F);
  EXPECT_GT(first.stride_distance, 0.0F);
}

namespace {

auto walk_pose_inputs() -> Animation::HumanoidLocomotionPoseInputs {
  using HP = Render::GL::HumanProportions;
  Animation::HumanoidLocomotionPoseInputs inputs{};
  inputs.hip_lateral_offset = HP::HIP_LATERAL_OFFSET;
  inputs.state = Animation::HumanoidMotionState::Walk;
  inputs.normalized_speed = 1.0F;
  inputs.locomotion_blend = 1.0F;
  inputs.stride_distance = 2.35F * Animation::humanoid_walk_cycle_time_for_speed(2.35F);
  inputs.walk_speed_multiplier = 1.0F;
  inputs.stance_width = 1.0F;
  inputs.arm_swing_amplitude = 1.0F;
  inputs.reference_walk_speed = 2.35F;
  inputs.reference_run_speed = 5.10F;
  inputs.ground_y = 0.0F;
  inputs.foot_y_offset = 0.02F;
  inputs.base_foot_l = {-0.20F, 0.02F, 0.02F};
  inputs.base_foot_r = {0.20F, 0.02F, -0.02F};
  return inputs;
}

auto run_pose_inputs() -> Animation::HumanoidLocomotionPoseInputs {
  auto inputs = walk_pose_inputs();
  inputs.state = Animation::HumanoidMotionState::Run;
  inputs.run_blend = 1.0F;
  inputs.stride_distance =
      inputs.reference_run_speed *
      Animation::humanoid_run_cycle_time_for_speed(inputs.reference_run_speed);
  return inputs;
}

// The gaits the game bakes, on legs of their real length.
auto gaits_on_real_legs() -> std::vector<Animation::HumanoidLocomotionPoseInputs> {
  using HP = Render::GL::HumanProportions;
  auto const body = Animation::resolve_humanoid_base_pose({
      .proportions = {.chest_y = HP::CHEST_Y,
                      .ground_y = HP::GROUND_Y,
                      .head_center_y = HP::HEAD_CENTER_Y,
                      .head_radius = HP::HEAD_RADIUS,
                      .neck_base_y = HP::NECK_BASE_Y,
                      .shoulder_y = HP::SHOULDER_Y,
                      .shoulder_width = HP::SHOULDER_WIDTH,
                      .waist_y = HP::WAIST_Y,
                      .foot_y_offset_default = HP::FOOT_Y_OFFSET_DEFAULT},
  });
  std::vector<Animation::HumanoidLocomotionPoseInputs> gaits;
  for (auto inputs : {walk_pose_inputs(), run_pose_inputs()}) {
    inputs.base_foot_l = body.foot_l;
    inputs.base_foot_r = body.foot_r;
    inputs.foot_y_offset = body.foot_y_offset;
    inputs.pelvis_y = body.pelvis.y;
    inputs.hip_vertical_offset = HP::HIP_VERTICAL_OFFSET;
    inputs.leg_length = HP::UPPER_LEG_LEN + HP::LOWER_LEG_LEN;
    for (float const lateral : {0.0F, -1.0F, 1.0F}) {
      inputs.travel_lateral = lateral;
      inputs.travel_alignment = 1.0F - std::abs(lateral);
      gaits.push_back(inputs);
    }
  }
  return gaits;
}

auto foot_z_samples(Animation::HumanoidLocomotionPoseInputs inputs,
                    int steps) -> std::vector<float> {
  std::vector<float> samples;
  samples.reserve(static_cast<std::size_t>(steps) + 1U);
  for (int i = 0; i <= steps; ++i) {
    inputs.cycle_phase = static_cast<float>(i) / static_cast<float>(steps);
    samples.push_back(Animation::resolve_humanoid_locomotion_pose(inputs).foot_l.z);
  }
  return samples;
}

} // namespace

TEST(AnimationCoreLocomotionManifest, PlantedSolesStayInPlaceAsHipsShift) {
  for (auto inputs : {walk_pose_inputs(), run_pose_inputs()}) {
    bool const run = inputs.state == Animation::HumanoidMotionState::Run;
    float const duty = run ? 0.32F : 0.60F;
    float const distance = run ? Animation::k_humanoid_run_cycle_distance
                               : Animation::k_humanoid_walk_cycle_distance;
    auto const first = Animation::resolve_humanoid_locomotion_pose(inputs);
    for (int step = 1; step <= 60; ++step) {
      inputs.cycle_phase = duty * static_cast<float>(step) / 60.0F;
      auto const sample = Animation::resolve_humanoid_locomotion_pose(inputs);
      EXPECT_NEAR(
          sample.foot_l.z + distance * inputs.cycle_phase, first.foot_l.z, 1.e-4F);
      EXPECT_NEAR(sample.foot_l.x, first.foot_l.x, 1.e-5F);
      EXPECT_NEAR(sample.foot_l.y -
                      Animation::humanoid_foot_contact_lift(sample.foot_pitch_l),
                  inputs.foot_y_offset,
                  1.e-4F);
    }
  }
}

TEST(AnimationCoreLocomotionManifest, HipsRideASmoothWaveAndCarryTheTrunkWithThem) {
  constexpr int k_steps = 256;
  for (auto inputs : gaits_on_real_legs()) {
    bool const run = inputs.state == Animation::HumanoidMotionState::Run;
    std::vector<float> hips;
    for (int step = 0; step < k_steps; ++step) {
      SCOPED_TRACE(::testing::Message() << (run ? "run" : "walk") << " sideways "
                                        << inputs.travel_lateral << " step " << step);
      inputs.cycle_phase = static_cast<float>(step) / static_cast<float>(k_steps);
      auto const pose = Animation::resolve_humanoid_locomotion_pose(inputs);
      hips.push_back(pose.pelvis_delta.y);
      EXPECT_FLOAT_EQ(pose.neck_delta.y, pose.pelvis_delta.y) << "his spine stretches";
      EXPECT_FLOAT_EQ(pose.head_delta.y, pose.pelvis_delta.y) << "his neck stretches";
      EXPECT_NEAR(pose.shoulder_l_delta.y, pose.pelvis_delta.y, 0.02F);
      EXPECT_NEAR(pose.shoulder_r_delta.y, pose.pelvis_delta.y, 0.02F);
    }
    auto const [lowest, highest] = std::minmax_element(hips.begin(), hips.end());
    float const bob = *highest - *lowest;
    EXPECT_GT(bob, run ? 0.06F : 0.03F);
    EXPECT_LT(bob, run ? 0.10F : 0.055F);
    for (int step = 0; step < k_steps; ++step) {
      auto const next = static_cast<std::size_t>((step + 1) % k_steps);
      EXPECT_LT(std::abs(hips[next] - hips[static_cast<std::size_t>(step)]),
                bob * 6.6F / static_cast<float>(k_steps))
          << "the hips jolt at step " << step << (run ? " of the run" : " of the walk");
    }
  }
}

TEST(AnimationCoreLocomotionManifest, LegsReachTheirGroundInEveryDirection) {
  for (auto inputs : gaits_on_real_legs()) {
    bool const run = inputs.state == Animation::HumanoidMotionState::Run;
    // Up to the moment the heel has left the ground for good.
    float const loaded = (run ? 0.32F : 0.60F) * 0.75F;
    for (int step = 0; step <= 48; ++step) {
      inputs.cycle_phase = loaded * static_cast<float>(step) / 48.0F;
      auto const pose = Animation::resolve_humanoid_locomotion_pose(inputs);
      EXPECT_NEAR(pose.foot_l.y -
                      Animation::humanoid_foot_contact_lift(pose.foot_pitch_l),
                  inputs.foot_y_offset,
                  0.010F)
          << (run ? "run" : "walk") << " sideways " << inputs.travel_lateral
          << ": the planted foot hangs in the air at phase " << inputs.cycle_phase;
    }
  }
}

TEST(AnimationCoreLocomotionManifest, FootVelocityMatchesAtTakeoffAndTouchdown) {
  for (auto inputs : {walk_pose_inputs(), run_pose_inputs()}) {
    bool const run = inputs.state == Animation::HumanoidMotionState::Run;
    for (float const boundary : {0.0F, run ? 0.32F : 0.60F}) {
      auto foot = [&](float t) {
        inputs.cycle_phase = t < 0.0F ? t + 1.0F : t;
        return Animation::resolve_humanoid_locomotion_pose(inputs).foot_l;
      };
      constexpr float dt = 0.00025F;
      auto const before = foot(boundary - dt);
      auto const at = foot(boundary);
      auto const after = foot(boundary + dt);
      EXPECT_NEAR((at.z - before.z) / dt, (after.z - at.z) / dt, 0.012F);
      EXPECT_NEAR((at.y - before.y) / dt, (after.y - at.y) / dt, 0.028F);
    }
  }
}

TEST(AnimationCoreLocomotionManifest, WalkSwingLeavesTheGroundWithoutAJerk) {
  constexpr int k_steps = 720;
  auto const samples = foot_z_samples(walk_pose_inputs(), k_steps);

  std::vector<float> deltas;
  deltas.reserve(samples.size());
  for (std::size_t i = 1; i < samples.size(); ++i) {
    deltas.push_back(std::abs(samples[i] - samples[i - 1U]));
  }
  auto const mean_delta = std::accumulate(deltas.begin(), deltas.end(), 0.0F) /
                          static_cast<float>(deltas.size());
  auto const worst_delta = *std::max_element(deltas.begin(), deltas.end());

  ASSERT_GT(mean_delta, 0.0F);
  EXPECT_LT(worst_delta, mean_delta * 3.0F);
}

TEST(AnimationCoreLocomotionManifest, WalkCycleClosesOnItself) {
  auto inputs = walk_pose_inputs();
  constexpr float k_step = 1.0F / 720.0F;

  inputs.cycle_phase = 0.0F;
  auto const start = Animation::resolve_humanoid_locomotion_pose(inputs);
  inputs.cycle_phase = 1.0F - k_step;
  auto const wrap = Animation::resolve_humanoid_locomotion_pose(inputs);
  inputs.cycle_phase = k_step;
  auto const next = Animation::resolve_humanoid_locomotion_pose(inputs);

  float const step_into_wrap = std::abs(start.foot_l.z - wrap.foot_l.z);
  float const step_after_wrap = std::abs(next.foot_l.z - start.foot_l.z);
  EXPECT_LT(step_into_wrap, 0.01F);
  EXPECT_NEAR(step_into_wrap, step_after_wrap, 0.004F);
  EXPECT_NEAR(start.foot_l.y, wrap.foot_l.y, 0.004F);
  EXPECT_NEAR(start.foot_pitch_l, wrap.foot_pitch_l, 0.05F);
}

TEST(AnimationCoreLocomotionManifest, WeightTransferIsContinuousAcrossTheStride) {
  // Include a jog just as the two stance intervals stop overlapping. Even
  // a very short flight must not produce a full-height hop in one frame.
  for (float const run : {0.0F, 0.36F, 1.0F}) {
    auto inputs = walk_pose_inputs();
    inputs.run_blend = run;
    inputs.stride_distance =
        std::lerp(inputs.stride_distance, run_pose_inputs().stride_distance, run);
    constexpr int k_samples = 2000;
    auto previous = Animation::resolve_humanoid_locomotion_pose(inputs);
    for (int i = 1; i <= k_samples; ++i) {
      inputs.cycle_phase = static_cast<float>(i) / k_samples;
      auto const pose = Animation::resolve_humanoid_locomotion_pose(inputs);
      ASSERT_NEAR(pose.pelvis_delta.x, previous.pelvis_delta.x, 0.001F);
      ASSERT_NEAR(pose.pelvis_delta.y, previous.pelvis_delta.y, 0.001F);
      ASSERT_NEAR(pose.head_delta.y, previous.head_delta.y, 0.001F);
      previous = pose;
    }
  }
}

TEST(AnimationCoreLocomotionManifest, WalkAndRunUseDistinctSupportRhythms) {
  auto walk = walk_pose_inputs();
  auto run = run_pose_inputs();

  walk.cycle_phase = 0.0F;
  auto const walk_transfer = Animation::resolve_humanoid_locomotion_pose(walk);
  walk.cycle_phase = 0.25F;
  auto const walk_mid_stance = Animation::resolve_humanoid_locomotion_pose(walk);
  EXPECT_GT(walk_mid_stance.pelvis_delta.y, walk_transfer.pelvis_delta.y + 0.01F);

  run.cycle_phase = 0.18F;
  auto const run_mid_stance = Animation::resolve_humanoid_locomotion_pose(run);
  run.cycle_phase = 0.43F;
  auto const run_flight = Animation::resolve_humanoid_locomotion_pose(run);
  EXPECT_GT(run_flight.pelvis_delta.y, run_mid_stance.pelvis_delta.y + 0.04F);
}

TEST(AnimationCoreLocomotionManifest, RunHasACompactAirborneSilhouette) {
  auto walk = walk_pose_inputs();
  auto run = run_pose_inputs();
  walk.cycle_phase = 0.43F;
  run.cycle_phase = walk.cycle_phase;

  auto const walk_pose = Animation::resolve_humanoid_locomotion_pose(walk);
  auto const run_pose = Animation::resolve_humanoid_locomotion_pose(run);
  float const walk_low_sole =
      std::min(walk_pose.foot_l.y -
                   Animation::humanoid_foot_contact_lift(walk_pose.foot_pitch_l),
               walk_pose.foot_r.y -
                   Animation::humanoid_foot_contact_lift(walk_pose.foot_pitch_r));
  float const run_low_sole = std::min(
      run_pose.foot_l.y - Animation::humanoid_foot_contact_lift(run_pose.foot_pitch_l),
      run_pose.foot_r.y - Animation::humanoid_foot_contact_lift(run_pose.foot_pitch_r));
  float const walk_track = std::abs(walk_pose.foot_r.x - walk_pose.foot_l.x);
  float const run_track = std::abs(run_pose.foot_r.x - run_pose.foot_l.x);

  EXPECT_GT(run_low_sole, walk_low_sole + 0.01F);
  EXPECT_LT(run_track, walk_track - 0.02F);
  EXPECT_GT(run_pose.hand_l_delta.y, walk_pose.hand_l_delta.y + 0.08F);
  EXPECT_GT(run_pose.shoulder_l_delta.z, walk_pose.shoulder_l_delta.z + 0.08F);
}

TEST(AnimationCoreLocomotionManifest, RunFoldsTheTrailingLegBeforeBringingItForward) {
  auto run = run_pose_inputs();
  run.cycle_phase = 0.52F;
  auto const recovery = Animation::resolve_humanoid_locomotion_pose(run);
  run.cycle_phase = 0.88F;
  auto const landing = Animation::resolve_humanoid_locomotion_pose(run);

  EXPECT_GT(recovery.foot_l.y, run.foot_y_offset + 0.35F);
  EXPECT_LT(recovery.foot_l.z, 0.0F);
  EXPECT_GT(landing.foot_l.z, recovery.foot_l.z);
  EXPECT_LT(landing.foot_l.y, recovery.foot_l.y - 0.15F);
  EXPECT_LT(recovery.foot_pitch_l, -0.95F);
  EXPECT_LT(std::abs(landing.foot_pitch_l), 0.20F);
}

TEST(AnimationCoreLocomotionManifest, AirborneToeClearsTheFloorThroughoutTheStride) {
  for (auto inputs : {walk_pose_inputs(), run_pose_inputs()}) {
    for (int step = 0; step < 240; ++step) {
      inputs.cycle_phase = static_cast<float>(step) / 240.0F;
      auto const sample = Animation::resolve_humanoid_locomotion_pose(inputs);
      float const rest_height = inputs.ground_y + inputs.foot_y_offset;
      auto check = [rest_height](float height, float pitch) {
        float const contact =
            rest_height + Animation::humanoid_foot_contact_lift(pitch);
        EXPECT_GE(height, contact - 0.002F);
      };
      check(sample.foot_l.y, sample.foot_pitch_l);
      check(sample.foot_r.y, sample.foot_pitch_r);
    }
  }
}

TEST(AnimationCoreHoldPoseManifest, RunningCarriesFollowTheStrideAndLoopCleanly) {
  for (auto kind : {Animation::HumanoidHeldPoseKind::SwordShieldCarry,
                    Animation::HumanoidHeldPoseKind::SpearIdle,
                    Animation::HumanoidHeldPoseKind::CasterChannel,
                    Animation::HumanoidHeldPoseKind::StaveCarry}) {
    Animation::HumanoidHeldPoseInputs inputs{};
    inputs.kind = kind;
    inputs.running = true;
    inputs.cycle_phase = 0.05F;
    auto const first = Animation::resolve_humanoid_held_pose(inputs);
    inputs.cycle_phase = 0.55F;
    auto const opposite = Animation::resolve_humanoid_held_pose(inputs);
    EXPECT_GT(std::abs(first.right_hand.z - opposite.right_hand.z), 0.08F);
    inputs.cycle_phase = 1.05F;
    auto const loop = Animation::resolve_humanoid_held_pose(inputs);
    EXPECT_NEAR(first.right_hand.z, loop.right_hand.z, 1.0e-5F);
    EXPECT_NEAR(first.right_hand.y, loop.right_hand.y, 1.0e-5F);

    inputs.running = false;
    inputs.cycle_phase = 0.05F;
    auto const walk = Animation::resolve_humanoid_held_pose(inputs);
    inputs.cycle_phase = 0.55F;
    auto const walk_opposite = Animation::resolve_humanoid_held_pose(inputs);
    EXPECT_FLOAT_EQ(walk.right_hand.z, walk_opposite.right_hand.z);
  }
}

TEST(AnimationCoreLocomotionManifest, WalkHeelStrikesWhileRunLandsMidfoot) {
  auto walk = walk_pose_inputs();
  auto run = run_pose_inputs();
  walk.cycle_phase = 0.0F;
  run.cycle_phase = 0.0F;

  auto const walk_pose = Animation::resolve_humanoid_locomotion_pose(walk);
  auto const run_pose = Animation::resolve_humanoid_locomotion_pose(run);

  EXPECT_GT(walk_pose.foot_pitch_l, 0.20F);
  EXPECT_LT(std::abs(run_pose.foot_pitch_l), walk_pose.foot_pitch_l * 0.25F)
      << "a run has to land close to flat rather than on the heel";
}

namespace {

auto stance_retreat_per_cycle(Animation::HumanoidLocomotionPoseInputs inputs,
                              float early_phase,
                              float late_phase) -> float {
  inputs.cycle_phase = early_phase;
  float const early = Animation::resolve_humanoid_locomotion_pose(inputs).foot_l.z;
  inputs.cycle_phase = late_phase;
  float const late = Animation::resolve_humanoid_locomotion_pose(inputs).foot_l.z;
  return (early - late) / (late_phase - early_phase);
}

} // namespace

TEST(AnimationCoreLocomotionManifest, WalkCadenceKeepsThePlantedFootStill) {
  float const retreat = stance_retreat_per_cycle(walk_pose_inputs(), 0.20F, 0.40F);
  ASSERT_GT(retreat, 0.0F);

  for (float const speed : {1.6F, 2.0F, 2.35F, 2.8F}) {
    float const cycle_time = Animation::humanoid_walk_cycle_time_for_speed(speed);
    EXPECT_NEAR(retreat, speed * cycle_time, retreat * 0.05F)
        << "walking at " << speed << " m/s slides the planted foot";
  }
}

TEST(AnimationCoreLocomotionManifest, RunCadenceKeepsThePlantedFootStill) {
  auto inputs = walk_pose_inputs();
  inputs.state = Animation::HumanoidMotionState::Run;
  inputs.run_blend = 1.0F;
  inputs.stride_distance = 0.0F;
  float const retreat = stance_retreat_per_cycle(inputs, 0.10F, 0.25F);
  ASSERT_GT(retreat, 0.0F);

  for (float const speed : {2.8F, 3.3F, 4.0F, 4.8F}) {
    float const cycle_time = Animation::humanoid_run_cycle_time_for_speed(speed);
    EXPECT_NEAR(retreat, speed * cycle_time, retreat * 0.05F)
        << "running at " << speed << " m/s slides the planted foot";
  }
}

TEST(AnimationCoreLocomotionManifest, CadenceFollowsTheBodyScaleNotTheWorldSpeed) {

  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.speed = 1.5F;
  inputs.sample_time = 1.0F;

  inputs.body_scale = 1.0F;
  auto const full_size = Animation::resolve_humanoid_locomotion_sample(inputs);
  inputs.body_scale = 0.5F;
  auto const half_size = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_NEAR(full_size.cycle_time,
              Animation::humanoid_walk_cycle_time_for_speed(1.5F),
              1.0e-4F);
  EXPECT_NEAR(half_size.cycle_time, full_size.cycle_time * 0.5F, 1.0e-3F);

  EXPECT_NEAR(half_size.stride_distance, full_size.stride_distance, 1.0e-3F);
}

TEST(AnimationCoreLocomotionManifest, FastMarchUsesLongerStepsOnlyGoingForward) {
  auto inputs = walking_inputs();
  inputs.body_scale = 0.55F;
  inputs.speed = 3.1F;
  auto const forward = step_locomotion(inputs, 0, 1, 0, 1, 60, 1.0F / 60);
  EXPECT_EQ(forward.state, Animation::HumanoidMotionState::Walk);
  EXPECT_GT(forward.run_presence, 0.99F);
  EXPECT_NEAR(forward.cycle_time * inputs.speed,
              inputs.body_scale * Animation::k_humanoid_run_cycle_distance,
              0.01F);
  auto const reverse = step_locomotion(inputs, 0, 1, 0, -1, 60, 1.0F / 60);
  EXPECT_TRUE(reverse.reverse_gait);
  EXPECT_FLOAT_EQ(reverse.run_presence, 0.0F);
  auto const side = step_locomotion(inputs, 0, 1, 1, 0, 60, 1.0F / 60);
  EXPECT_FLOAT_EQ(side.run_presence, 0.0F);
}

TEST(AnimationCoreLocomotionManifest, SprintMatchesGroundSpeedAndKeepsBothContacts) {
  auto inputs = walking_inputs();
  inputs.movement_state = Animation::MovementState::Run;
  inputs.motion_state = Animation::HumanoidMotionState::Run;
  inputs.body_scale = 0.55F;
  inputs.speed = 6.2F;
  inputs.has_persistent_state = inputs.allow_persistent_update = true;
  auto const start = Animation::resolve_humanoid_locomotion_sample(inputs);
  inputs.previous = start.persistent;
  float previous = start.cycle_phase;
  for (int step = 1; step <= 100; ++step) {
    inputs.sample_time = start.cycle_time * step / 100.0F;
    auto const sample = Animation::resolve_humanoid_locomotion_sample(inputs);
    float const delta = Animation::wrap_locomotion_phase(sample.cycle_phase - previous);
    EXPECT_GT(delta, 0.0F);
    EXPECT_LT(delta, 0.015F);
    if (step < 100 && step % 50 <= 15) {
      float const elapsed = start.cycle_time * (step % 50) / 100.0F;
      float const phase = sample.cycle_phase - (step >= 50 ? 0.5F : 0.0F);
      EXPECT_NEAR(inputs.body_scale * Animation::k_humanoid_run_cycle_distance * phase,
                  inputs.speed * elapsed,
                  1.e-4F);
    }
    previous = sample.cycle_phase;
    inputs.previous = sample.persistent;
  }
}

TEST(AnimationCoreLocomotionManifest, ArmSwingStaysWithinTheArmsReach) {
  constexpr float k_arm_length = 0.55F;
  for (auto inputs : {walk_pose_inputs(), run_pose_inputs()}) {
    inputs.arm_pendulum_length = k_arm_length;

    for (int step = 0; step < 64; ++step) {
      inputs.cycle_phase = static_cast<float>(step) / 64.0F;
      auto const pose = Animation::resolve_humanoid_locomotion_pose(inputs);

      constexpr float k_walk_hang_allowance = 0.05F;
      std::pair<Animation::PoseVec3, Animation::PoseVec3> const arms[] = {
          {pose.hand_l_delta, pose.shoulder_l_delta},
          {pose.hand_r_delta, pose.shoulder_r_delta}};
      for (auto const& [hand, shoulder] : arms) {
        float const dx = hand.x - shoulder.x;
        float const dy = -k_arm_length + (hand.y - shoulder.y);
        float const dz = hand.z - shoulder.z;
        float const reach = std::sqrt((dx * dx) + (dy * dy) + (dz * dz));
        EXPECT_LE(reach, k_arm_length + k_walk_hang_allowance)
            << "the swing straightens the elbow at phase " << inputs.cycle_phase;
      }
    }
  }
}

TEST(AnimationCoreLocomotionManifest, PelvisLeansOverTheSupportingLeg) {
  auto inputs = walk_pose_inputs();

  inputs.cycle_phase = 0.25F;
  auto const left_stance = Animation::resolve_humanoid_locomotion_pose(inputs);
  inputs.cycle_phase = 0.75F;
  auto const right_stance = Animation::resolve_humanoid_locomotion_pose(inputs);

  EXPECT_LT(left_stance.pelvis_delta.x, -0.01F);
  EXPECT_GT(right_stance.pelvis_delta.x, 0.01F);

  EXPECT_LT(left_stance.shoulder_l_delta.x, 0.0F);
  EXPECT_GT(std::abs(left_stance.pelvis_delta.x),
            std::abs(left_stance.shoulder_l_delta.x));
}

TEST(AnimationCoreLocomotionManifest, PelvisCounterRotatesAgainstTheShoulders) {
  auto inputs = walk_pose_inputs();

  for (float const phase : {0.05F, 0.20F, 0.55F, 0.70F}) {
    inputs.cycle_phase = phase;
    auto const pose = Animation::resolve_humanoid_locomotion_pose(inputs);
    float const hip_lead = pose.hip_l_delta.z - pose.hip_r_delta.z;
    float const shoulder_lead = pose.shoulder_l_delta.z - pose.shoulder_r_delta.z;
    EXPECT_LT(hip_lead * shoulder_lead, 0.0F)
        << "hips and shoulders rotate together at phase " << phase;
  }
}

TEST(AnimationCoreLocomotionManifest, GaitKeepsCyclingWhileTheStrideBlendsOut) {
  auto const walking =
      step_locomotion(walking_inputs(), 0.0F, 1.0F, 0.0F, 1.0F, 60, 1.0F / 60.0F);
  ASSERT_GT(walking.locomotion_blend, 0.5F);

  auto inputs = walking_inputs();
  inputs.movement_state = Animation::MovementState::Idle;
  inputs.motion_state = Animation::HumanoidMotionState::Idle;
  inputs.speed = 0.0F;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  inputs.previous = walking.persistent;
  inputs.sample_time = walking.persistent.last_sample_time;

  auto previous = walking;
  float advanced = 0.0F;
  for (int frame = 0; frame < 6; ++frame) {
    inputs.sample_time += 1.0F / 60.0F;
    auto const sample = Animation::resolve_humanoid_locomotion_sample(inputs);
    float delta = sample.cycle_phase - previous.cycle_phase;
    if (delta < -0.5F) {
      delta += 1.0F;
    }
    EXPECT_GT(delta, 0.0F);
    advanced += delta;
    EXPECT_NEAR(sample.cycle_time, walking.cycle_time, 1.0e-4F);
    inputs.previous = sample.persistent;
    previous = sample;
  }

  EXPECT_NEAR(advanced, (6.0F / 60.0F) / walking.cycle_time, 0.02F);
  EXPECT_LT(previous.locomotion_blend, walking.locomotion_blend);
}

TEST(HumanoidBake, NoClipStretchesTheNeckOrTheSpine) {
  using Bone = Render::Humanoid::HumanoidBone;
  auto const at = [](auto const& palette, Bone bone) {
    return palette[static_cast<std::size_t>(bone)].column(3).toVector3D();
  };
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  float const neck = (at(bind, Bone::Head) - at(bind, Bone::Neck)).length();
  float const spine = (at(bind, Bone::Neck) - at(bind, Bone::Pelvis)).length();
  std::vector<QMatrix4x4> palette;
  for (auto const profile : Render::Humanoid::humanoid_bake_profiles()) {
    auto const& recipe = Render::Humanoid::humanoid_bake_recipe(profile);
    for (std::size_t i = 0; i < recipe.clips.size(); ++i) {
      for (std::uint32_t frame = 0; frame < recipe.clips[i].frame_count; ++frame) {
        palette.clear();
        recipe.bake_clip_frame(i, frame, palette, nullptr);
        SCOPED_TRACE(::testing::Message() << recipe.clips[i].name << " frame " << frame
                                          << " profile " << static_cast<int>(profile));
        ASSERT_NEAR(
            (at(palette, Bone::Head) - at(palette, Bone::Neck)).length(), neck, 0.001F);
        ASSERT_LT((at(palette, Bone::Neck) - at(palette, Bone::Pelvis)).length(),
                  spine * 1.031F);
      }
    }
  }
}

namespace {

struct SwingSample {
  QVector3D hand;
  QVector3D blade_axis;
  QVector3D lead_foot;
};

auto bake_sword_swing(std::string_view clip_name) -> std::vector<SwingSample> {
  auto const& manifest =
      Render::Humanoid::humanoid_bake_recipe(Render::Humanoid::BakeProfile::SwordReady);
  std::size_t clip_index = manifest.clips.size();
  for (std::size_t i = 0; i < manifest.clips.size(); ++i) {
    if (manifest.clips[i].name == clip_name) {
      clip_index = i;
      break;
    }
  }
  if (clip_index >= manifest.clips.size() || manifest.bake_clip_frame == nullptr) {
    return {};
  }

  constexpr auto k_hand_r =
      static_cast<std::size_t>(Render::Humanoid::HumanoidBone::HandR);
  auto const lead_foot = static_cast<std::size_t>(
      clip_name == "rpg_sword_slash_right" ? Render::Humanoid::HumanoidBone::FootL
                                           : Render::Humanoid::HumanoidBone::FootR);
  std::vector<SwingSample> samples;
  samples.reserve(manifest.clips[clip_index].frame_count);
  for (std::uint32_t frame = 0; frame < manifest.clips[clip_index].frame_count;
       ++frame) {
    std::vector<QMatrix4x4> palettes;
    manifest.bake_clip_frame(clip_index, frame, palettes, nullptr);
    if (palettes.size() <= std::max(k_hand_r, lead_foot)) {
      return {};
    }
    samples.push_back({palettes[k_hand_r].column(3).toVector3D(),
                       palettes[k_hand_r].column(1).toVector3D().normalized(),
                       palettes[lead_foot].column(3).toVector3D()});
  }
  return samples;
}

auto angle_between(const QVector3D& a, const QVector3D& b) -> float {
  return std::acos(std::clamp(QVector3D::dotProduct(a, b), -1.0F, 1.0F));
}

} // namespace

TEST(HumanoidSwordSwing, RpgCutsPlantTheLeadFootThroughContact) {
  for (auto const* clip : {"rpg_sword_slash_left", "rpg_sword_slash_right"}) {
    auto const samples = bake_sword_swing(clip);
    ASSERT_GE(samples.size(), 8U);
    std::size_t const start = static_cast<std::size_t>(
        std::ceil(0.56F * static_cast<float>(samples.size() - 1)));
    std::size_t const end = static_cast<std::size_t>(
        std::floor(0.74F * static_cast<float>(samples.size() - 1)));
    ASSERT_GT(end, start);
    for (std::size_t i = start + 1; i <= end; ++i) {
      EXPECT_LT((samples[i].lead_foot - samples[start].lead_foot).length(), 0.002F)
          << clip << " frame " << i;
    }
  }
}

TEST(HumanoidSwordSwing, RpgCutsSweepWithoutStallingOnAKey) {
  for (auto const* clip : {"rpg_sword_slash_left",
                           "rpg_sword_slash_right",
                           "rpg_sword_overhead",
                           "rpg_sword_finisher"}) {
    auto const samples = bake_sword_swing(clip);
    ASSERT_GE(samples.size(), 8U) << clip;

    std::vector<float> steps;
    steps.reserve(samples.size());
    for (std::size_t i = 1; i + 1 < samples.size(); ++i) {
      steps.push_back(angle_between(samples[i - 1U].blade_axis, samples[i].blade_axis));
    }
    auto const total = std::accumulate(steps.begin(), steps.end(), 0.0F);
    auto const mean = total / static_cast<float>(steps.size());
    auto const slowest = *std::min_element(steps.begin(), steps.end());
    auto const fastest = *std::max_element(steps.begin(), steps.end());

    EXPECT_GT(slowest, mean * 0.05F) << clip << ": blade stalls mid-swing";
    EXPECT_LT(fastest, mean * 6.0F) << clip << ": blade whips through one frame";
  }
}

TEST(HumanoidSwordSwing, RpgCutsReturnToTheGuardTheyStartedFrom) {
  for (auto const* clip : {"rpg_sword_slash_left",
                           "rpg_sword_slash_right",
                           "rpg_sword_overhead",
                           "rpg_sword_thrust",
                           "rpg_sword_finisher"}) {
    auto const samples = bake_sword_swing(clip);
    ASSERT_GE(samples.size(), 8U) << clip;

    EXPECT_LT((samples.front().hand - samples.back().hand).length(), 0.08F) << clip;
    EXPECT_LT(angle_between(samples.front().blade_axis, samples.back().blade_axis),
              0.20F)
        << clip;
  }
}

TEST(AnimationCoreLocomotionManifest, StridePresenceIsFullEvenForASlowWalk) {
  auto slow = walking_inputs();
  slow.speed = 0.9F;
  auto const sample = step_locomotion(slow, 0.0F, 1.0F, 0.0F, 1.0F, 120, 1.0F / 60.0F);

  EXPECT_LT(sample.locomotion_blend, 0.75F);
  EXPECT_GT(sample.locomotion_presence, 0.99F);
  EXPECT_LT(sample.run_presence, 0.01F);

  auto fast = walking_inputs();
  fast.speed = 2.4F;
  auto const brisk = step_locomotion(fast, 0.0F, 1.0F, 0.0F, 1.0F, 120, 1.0F / 60.0F);
  EXPECT_NEAR(brisk.locomotion_presence, sample.locomotion_presence, 0.01F);

  auto running = walking_inputs();
  running.movement_state = Animation::MovementState::Run;
  running.motion_state = Animation::HumanoidMotionState::Run;
  running.speed = 4.6F;
  auto const sprint =
      step_locomotion(running, 0.0F, 1.0F, 0.0F, 1.0F, 120, 1.0F / 60.0F);
  EXPECT_GT(sprint.run_presence, 0.99F);
}

TEST(AnimationCoreSelectionManifest, LocomotionCrossfadePicksTheTwoLeadingClips) {
  auto const standing = Animation::resolve_locomotion_crossfade({
      .resolved = Animation::StateId::Idle,
      .locomotion_presence = 0.0F,
      .run_presence = 0.0F,
  });
  EXPECT_FALSE(standing.active);
  EXPECT_EQ(standing.primary, Animation::StateId::Idle);

  auto const walking = Animation::resolve_locomotion_crossfade({
      .resolved = Animation::StateId::Walk,
      .locomotion_presence = 1.0F,
      .run_presence = 0.0F,
  });
  EXPECT_FALSE(walking.active);
  EXPECT_EQ(walking.primary, Animation::StateId::Walk);

  auto const starting = Animation::resolve_locomotion_crossfade({
      .resolved = Animation::StateId::Walk,
      .locomotion_presence = 0.35F,
      .run_presence = 0.0F,
  });
  EXPECT_TRUE(starting.active);
  EXPECT_EQ(starting.primary, Animation::StateId::Walk);
  EXPECT_EQ(starting.secondary, Animation::StateId::Idle);
  EXPECT_NEAR(starting.secondary_weight, 0.65F, 1.0e-4F);

  auto const stopping = Animation::resolve_locomotion_crossfade({
      .resolved = Animation::StateId::Idle,
      .locomotion_presence = 0.80F,
      .run_presence = 0.0F,
  });
  EXPECT_TRUE(stopping.active);
  EXPECT_EQ(stopping.primary, Animation::StateId::Idle);
  EXPECT_EQ(stopping.secondary, Animation::StateId::Walk);
  EXPECT_NEAR(stopping.secondary_weight, 0.80F, 1.0e-4F);

  auto const breaking_into_a_run = Animation::resolve_locomotion_crossfade({
      .resolved = Animation::StateId::Run,
      .locomotion_presence = 1.0F,
      .run_presence = 0.6F,
  });
  EXPECT_TRUE(breaking_into_a_run.active);
  EXPECT_EQ(breaking_into_a_run.primary, Animation::StateId::Run);
  EXPECT_EQ(breaking_into_a_run.secondary, Animation::StateId::Walk);
  EXPECT_NEAR(breaking_into_a_run.secondary_weight, 0.40F, 1.0e-4F);
}

TEST(AnimationCoreLocomotionManifest, MotionStateOwnsWalkRunSelection) {
  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.speed = 3.30F;
  inputs.sample_time = 1.0F;

  auto const walking = Animation::resolve_humanoid_locomotion_sample(inputs);
  EXPECT_EQ(walking.state, Animation::HumanoidMotionState::Walk);

  inputs.movement_state = Animation::MovementState::Run;
  inputs.motion_state = Animation::HumanoidMotionState::Run;
  inputs.speed = 1.20F;
  auto const running = Animation::resolve_humanoid_locomotion_sample(inputs);
  EXPECT_EQ(running.state, Animation::HumanoidMotionState::Run);
}

TEST(AnimationCoreLocomotionManifest, WalkCadenceTightensAsSpeedRises) {
  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.sample_time = 1.0F;

  inputs.speed = 1.25F;
  auto const slow_walk = Animation::resolve_humanoid_locomotion_sample(inputs);

  inputs.speed = 2.35F;
  auto const brisk_walk = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_GT(slow_walk.cycle_time, brisk_walk.cycle_time);
  EXPECT_LT(slow_walk.stride_distance, brisk_walk.stride_distance);
}

TEST(AnimationCoreLocomotionManifest, IdlePhaseAdvancesOverTime) {
  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Idle;
  inputs.motion_state = Animation::HumanoidMotionState::Idle;
  inputs.sample_time = 0.10F;
  inputs.phase_offset = 0.125F;

  auto const first = Animation::resolve_humanoid_locomotion_sample(inputs);

  inputs.sample_time = 0.90F;
  auto const second = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_FLOAT_EQ(first.cycle_time, 1.6F);
  EXPECT_LT(first.cycle_phase, second.cycle_phase);
  EXPECT_NEAR(first.cycle_phase, 0.140625F, 1.0e-6F);
  EXPECT_NEAR(second.cycle_phase, 0.640625F, 1.0e-6F);
  EXPECT_FLOAT_EQ(first.stride_distance, 0.0F);
  EXPECT_FLOAT_EQ(second.stride_distance, 0.0F);
}

TEST(AnimationCoreLocomotionManifest,
     PersistentStateKeepsPhaseAdvancingDuringCadenceChanges) {
  auto wrapped_forward_delta = [](float start, float end) {
    float delta = end - start;
    if (delta < 0.0F) {
      delta += 1.0F;
    }
    return delta;
  };

  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.phase_offset = 0.125F;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  inputs.sample_time = 1.00F;
  inputs.speed = 1.25F;

  auto const first = Animation::resolve_humanoid_locomotion_sample(inputs);
  ASSERT_TRUE(first.write_persistent_state);

  inputs.previous = first.persistent;
  inputs.sample_time += 1.0F / 60.0F;
  inputs.speed = 2.35F;
  auto const second = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_GT(wrapped_forward_delta(first.cycle_phase, second.cycle_phase), 0.01F);
  EXPECT_LT(second.cycle_time, first.cycle_time);
}

TEST(AnimationCoreLocomotionManifest, PersistentStatePreservesPhaseAcrossWalkRun) {
  auto wrapped_phase_delta = [](float a, float b) {
    float const direct = std::abs(a - b);
    return std::min(direct, 1.0F - direct);
  };

  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.phase_offset = 0.125F;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  inputs.sample_time = 1.50F;
  inputs.speed = 2.30F;

  auto const walking = Animation::resolve_humanoid_locomotion_sample(inputs);

  inputs.previous = walking.persistent;
  inputs.movement_state = Animation::MovementState::Run;
  inputs.motion_state = Animation::HumanoidMotionState::Run;
  inputs.sample_time += 1.0F / 60.0F;
  inputs.speed = 5.10F;
  auto const running = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_EQ(walking.state, Animation::HumanoidMotionState::Walk);
  EXPECT_EQ(running.state, Animation::HumanoidMotionState::Run);
  EXPECT_LT(wrapped_phase_delta(walking.cycle_phase, running.cycle_phase), 0.08F);
  EXPECT_GT(running.run_blend, 0.0F);
}

TEST(AnimationCoreLocomotionManifest, DisabledPersistentWritesReturnPreviewOnly) {
  Animation::HumanoidLocomotionInputs inputs{};
  inputs.movement_state = Animation::MovementState::Walk;
  inputs.motion_state = Animation::HumanoidMotionState::Walk;
  inputs.phase_offset = 0.125F;
  inputs.has_persistent_state = true;
  inputs.allow_persistent_update = true;
  inputs.sample_time = 0.75F;
  inputs.speed = 2.30F;
  auto const seeded = Animation::resolve_humanoid_locomotion_sample(inputs);
  ASSERT_TRUE(seeded.write_persistent_state);

  inputs.previous = seeded.persistent;
  inputs.allow_persistent_update = false;
  inputs.movement_state = Animation::MovementState::Run;
  inputs.motion_state = Animation::HumanoidMotionState::Run;
  inputs.sample_time += 1.0F / 60.0F;
  inputs.speed = 5.10F;
  auto const preview = Animation::resolve_humanoid_locomotion_sample(inputs);

  EXPECT_FALSE(preview.write_persistent_state);
  EXPECT_FLOAT_EQ(preview.persistent.phase, seeded.persistent.phase);
  EXPECT_FLOAT_EQ(preview.persistent.filtered_speed, seeded.persistent.filtered_speed);
  EXPECT_FLOAT_EQ(preview.persistent.run_blend, seeded.persistent.run_blend);
  EXPECT_EQ(preview.persistent.state, seeded.persistent.state);
  EXPECT_GT(preview.run_blend, seeded.persistent.run_blend);
}

TEST(AnimationCoreIntentManifest, MeleeLockPrioritizesAttackOverLocomotion) {
  auto const intent = Animation::resolve_humanoid_intent({
      .locomotion = Animation::MovementState::Walk,
      .is_attacking = true,
      .is_melee = true,
      .is_in_melee_lock = true,
      .attack_family = Animation::CombatAttackFamily::Sword,
  });

  EXPECT_EQ(intent.semantic.action, Animation::ActionIntent::AttackMelee);
  EXPECT_TRUE(intent.semantic.prioritize_action_over_locomotion);
  EXPECT_EQ(Animation::pose_intent_for_semantic_intent(intent.semantic),
            Animation::PoseIntent::AttackMelee);
}

TEST(AnimationCoreIntentManifest, ChaseMovementKeepsLocomotionUnlessLocked) {
  auto const intent = Animation::resolve_humanoid_intent({
      .locomotion = Animation::MovementState::Walk,
      .has_chase_intent = true,
      .is_attacking = true,
      .is_melee = true,
      .combat_phase = Animation::CombatPhase::Strike,
      .attack_family = Animation::CombatAttackFamily::Sword,
  });

  EXPECT_EQ(intent.semantic.action, Animation::ActionIntent::AttackMelee);
  EXPECT_FALSE(intent.semantic.prioritize_action_over_locomotion);
  EXPECT_EQ(Animation::pose_intent_for_semantic_intent(intent.semantic),
            Animation::PoseIntent::Walk);
}

TEST(AnimationCoreIntentManifest, MountedSwordAndSpearResolveDifferentActions) {
  auto const sword = Animation::resolve_humanoid_intent({
      .is_mounted = true,
      .is_attacking = true,
      .is_melee = true,
      .attack_family = Animation::CombatAttackFamily::Sword,
  });
  EXPECT_EQ(sword.semantic.action, Animation::ActionIntent::AttackMelee);
  EXPECT_TRUE(sword.semantic.prioritize_action_over_locomotion);

  auto const spear = Animation::resolve_humanoid_intent({
      .is_mounted = true,
      .is_attacking = true,
      .is_melee = true,
      .attack_family = Animation::CombatAttackFamily::Spear,
  });
  EXPECT_EQ(spear.semantic.action, Animation::ActionIntent::AttackSpear);
  EXPECT_TRUE(spear.semantic.prioritize_action_over_locomotion);
}

TEST(AnimationCoreIntentManifest, HoldAttackUsesHeldMeleeOrRangedPose) {
  auto const melee = Animation::resolve_humanoid_intent({
      .is_in_hold_mode = true,
      .is_attacking = true,
      .is_melee = true,
      .attack_family = Animation::CombatAttackFamily::None,
  });
  EXPECT_EQ(melee.semantic.action, Animation::ActionIntent::AttackMelee);
  EXPECT_EQ(melee.semantic.stance, Animation::StanceIntent::Hold);

  auto const ranged = Animation::resolve_humanoid_intent({
      .is_in_hold_mode = true,
      .is_attacking = true,
      .is_melee = false,
      .attack_family = Animation::CombatAttackFamily::Bow,
  });
  EXPECT_EQ(ranged.semantic.action, Animation::ActionIntent::AttackRanged);
  EXPECT_EQ(ranged.semantic.stance, Animation::StanceIntent::Hold);
}

TEST(AnimationCoreIntentManifest, LifecycleActionsOverrideCombatIntent) {
  auto const dying = Animation::resolve_humanoid_intent({
      .is_dying = true,
      .is_attacking = true,
      .is_melee = true,
      .attack_family = Animation::CombatAttackFamily::Sword,
  });
  EXPECT_EQ(dying.semantic.action, Animation::ActionIntent::Dying);

  auto const hit = Animation::resolve_humanoid_intent({
      .is_hit_reacting = true,
      .is_attacking = true,
      .is_melee = true,
      .attack_family = Animation::CombatAttackFamily::Sword,
  });
  EXPECT_EQ(hit.semantic.action, Animation::ActionIntent::HitReaction);
}

TEST(AnimationCoreIndividuality, GaitOffsetIsDeterministicAndBounded) {
  Animation::SoldierIndividualityInputs const inputs{
      .soldier_seed = 0x12345678U, .row = 1, .col = 2, .rows = 3, .cols = 4};
  auto const first = Animation::resolve_soldier_individuality(inputs);
  auto const second = Animation::resolve_soldier_individuality(inputs);

  EXPECT_FLOAT_EQ(first.gait_phase_offset, second.gait_phase_offset);
  EXPECT_GE(first.gait_phase_offset, 0.0F);
  EXPECT_LE(first.gait_phase_offset, 0.25F);
}

TEST(AnimationCoreIndividuality, ALoneFigureIsNotDesynchronizedFromAnything) {
  auto const alone = Animation::resolve_soldier_individuality({
      .soldier_seed = 0x12345678U,
      .single_soldier = true,
  });

  EXPECT_FLOAT_EQ(alone.gait_phase_offset, 0.0F);
  EXPECT_FLOAT_EQ(alone.cadence_scale, 1.0F);
  EXPECT_FLOAT_EQ(alone.swing_phase_offset, 0.0F);
  EXPECT_FLOAT_EQ(alone.swing_tempo_scale, 1.0F);
  EXPECT_FLOAT_EQ(alone.swing_plane_offset, 0.0F);
}

TEST(AnimationCoreIndividuality, NeighboursGetGenuinelyDifferentStrideAndSwing) {

  auto const left = Animation::resolve_soldier_individuality(
      {.soldier_seed = 0x11111111U, .row = 0, .col = 0, .rows = 2, .cols = 4});
  auto const right = Animation::resolve_soldier_individuality(
      {.soldier_seed = 0x22222222U, .row = 0, .col = 1, .rows = 2, .cols = 4});

  EXPECT_NE(left.gait_phase_offset, right.gait_phase_offset);
  EXPECT_NE(left.cadence_scale, right.cadence_scale);
  EXPECT_NE(left.swing_phase_offset, right.swing_phase_offset);
  EXPECT_NE(left.swing_plane_offset, right.swing_plane_offset);

  EXPECT_LT(std::abs(left.cadence_scale - right.cadence_scale),
            2.0F * Animation::k_individuality_cadence_spread);
  EXPECT_LT(std::abs(left.swing_plane_offset - right.swing_plane_offset),
            2.0F * Animation::k_individuality_swing_spread);
}

TEST(AnimationCoreLayoutManifest, SingleSoldierPolicyHasNoJitter) {
  auto const policy = Animation::resolve_soldier_layout_policy({
      .idx = 0,
      .row = 0,
      .col = 0,
      .rows = 1,
      .cols = 1,
      .formation_spacing = 1.0F,
      .seed = 0xCAFEBABEU,
      .force_single_soldier = true,
      .melee_attack = false,
      .sample_time = 0.0F,
  });

  EXPECT_EQ(policy.row_index, 0U);
  EXPECT_EQ(policy.col_index, 0U);
  EXPECT_EQ(policy.rank_band, 0U);
  EXPECT_EQ(policy.inst_seed, 0xCAFEBABEU);
  EXPECT_FLOAT_EQ(policy.offset_x_delta, 0.0F);
  EXPECT_FLOAT_EQ(policy.offset_z_delta, 0.0F);
  EXPECT_FLOAT_EQ(policy.vertical_jitter, 0.0F);
  EXPECT_FLOAT_EQ(policy.yaw_delta, 0.0F);
  EXPECT_FLOAT_EQ(policy.individuality.gait_phase_offset, 0.0F);
}

TEST(AnimationCoreLayoutManifest, MultiSoldierPolicyOwnsRankSeedAndJitter) {
  auto const policy = Animation::resolve_soldier_layout_policy({
      .idx = 3,
      .row = 1,
      .col = 1,
      .rows = 3,
      .cols = 2,
      .formation_spacing = 1.25F,
      .seed = 0x12345678U,
      .force_single_soldier = false,
      .melee_attack = false,
      .sample_time = 2.5F,
  });

  EXPECT_EQ(policy.row_index, 1U);
  EXPECT_EQ(policy.col_index, 1U);
  EXPECT_EQ(policy.rank_band, 1U);
  EXPECT_EQ(policy.inst_seed, 0x12345678U ^ std::uint32_t(3 * 9176U));
  EXPECT_NE(policy.vertical_jitter, 0.0F);
  EXPECT_NE(policy.yaw_delta, 0.0F);
  EXPECT_GE(policy.individuality.gait_phase_offset, 0.0F);
  EXPECT_LE(policy.individuality.gait_phase_offset, 0.25F);
}

TEST(AnimationCoreLayoutManifest, MeleeAttackKeepsFormationRootStable) {
  Animation::SoldierLayoutPolicyInputs inputs{};
  inputs.idx = 3;
  inputs.row = 1;
  inputs.col = 1;
  inputs.rows = 2;
  inputs.cols = 2;
  inputs.formation_spacing = 1.25F;
  inputs.seed = 0x12345678U;
  inputs.force_single_soldier = false;
  inputs.sample_time = 2.5F;

  auto const idle = Animation::resolve_soldier_layout_policy(inputs);
  inputs.melee_attack = true;
  auto const melee = Animation::resolve_soldier_layout_policy(inputs);

  EXPECT_FLOAT_EQ(idle.vertical_jitter, melee.vertical_jitter);
  EXPECT_FLOAT_EQ(idle.individuality.gait_phase_offset,
                  melee.individuality.gait_phase_offset);
  EXPECT_FLOAT_EQ(idle.offset_x_delta, melee.offset_x_delta);
  EXPECT_FLOAT_EQ(idle.offset_z_delta, melee.offset_z_delta);
  EXPECT_FLOAT_EQ(idle.yaw_delta, melee.yaw_delta);
}

TEST(AnimationCoreStateManifest, ActionFlagsGateHoldAndGuardTargets) {
  auto const melee_attack_targets = Animation::resolve_humanoid_stance_targets({
      .hold_requested = true,
      .hold_exit_requested = false,
      .raw_guard_requested = true,
      .hold_entry_progress = 0.75F,
      .previous_hold_pose_progress = 0.5F,
      .action =
          {
              .is_attacking = true,
              .is_melee = true,
          },
  });
  EXPECT_FALSE(melee_attack_targets.hold);
  EXPECT_TRUE(melee_attack_targets.exiting_hold);
  EXPECT_FLOAT_EQ(melee_attack_targets.hold_entry_progress, 0.0F);
  EXPECT_FLOAT_EQ(melee_attack_targets.hold_exit_progress, 0.0F);
  EXPECT_FALSE(melee_attack_targets.guard);

  auto const ranged_attack_targets = Animation::resolve_humanoid_stance_targets({
      .hold_requested = true,
      .hold_exit_requested = false,
      .raw_guard_requested = true,
      .hold_entry_progress = 1.25F,
      .action =
          {
              .is_attacking = true,
              .is_melee = false,
          },
  });
  EXPECT_TRUE(ranged_attack_targets.hold);
  EXPECT_FALSE(ranged_attack_targets.exiting_hold);
  EXPECT_FLOAT_EQ(ranged_attack_targets.hold_entry_progress, 1.0F);
  EXPECT_FALSE(ranged_attack_targets.guard);

  auto const spear_attack_targets = Animation::resolve_humanoid_stance_targets({
      .hold_requested = true,
      .hold_entry_progress = 1.0F,
      .action =
          {
              .is_attacking = true,
              .is_melee = true,
              .preserves_hold_pose = true,
          },
  });
  EXPECT_TRUE(spear_attack_targets.hold);
  EXPECT_FALSE(spear_attack_targets.exiting_hold);
  EXPECT_FLOAT_EQ(spear_attack_targets.hold_entry_progress, 1.0F);

  auto const held_hit_targets = Animation::resolve_humanoid_stance_targets({
      .hold_requested = true,
      .hold_entry_progress = 1.0F,
      .action =
          {
              .preserves_hold_pose = true,
              .is_hit_reacting = true,
          },
  });
  EXPECT_TRUE(held_hit_targets.hold);
  EXPECT_FALSE(held_hit_targets.exiting_hold);
}

TEST(AnimationCoreStateManifest, HoldExitRequestCarriesAuthoredExitProgress) {
  auto const targets = Animation::resolve_humanoid_stance_targets({
      .hold_requested = false,
      .hold_exit_requested = true,
      .hold_exit_progress = 1.2F,
  });

  EXPECT_FALSE(targets.hold);
  EXPECT_TRUE(targets.exiting_hold);
  EXPECT_FLOAT_EQ(targets.hold_exit_progress, 1.0F);
}

TEST(AnimationCoreStateManifest, FirstPersistentSampleStartsPoseBlendsAtRest) {
  auto const state = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 3.0F,
      .previous_initialized = false,
      .is_active = false,
      .stance =
          {
              .hold = true,
              .hold_entry_progress = 1.0F,
              .guard = true,
          },
      .guard_enter_duration = 1.0F,
      .guard_exit_duration = 1.0F,
      .hold_enter_duration = 1.5F,
      .hold_exit_duration = 2.0F,
  });

  EXPECT_TRUE(state.initialized);
  EXPECT_FLOAT_EQ(state.last_sample_time, 3.0F);
  EXPECT_TRUE(state.is_guarding);
  EXPECT_TRUE(state.is_in_hold_mode);
  EXPECT_FLOAT_EQ(state.guard_pose_progress, 0.0F);
  EXPECT_FLOAT_EQ(state.hold_pose_progress, 0.0F);
  EXPECT_FLOAT_EQ(state.hold_entry_progress, 0.0F);
  EXPECT_FLOAT_EQ(state.idle_duration, 0.0F);
}

TEST(AnimationCoreStateManifest, PersistentGuardBlendsInAndOut) {
  auto const entering = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 1.75F,
      .previous_initialized = true,
      .previous_sample_time = 1.0F,
      .previous_guard_pose_progress = 0.0F,
      .stance = {.guard = true},
      .guard_enter_duration = 1.5F,
      .guard_exit_duration = 2.0F,
  });
  EXPECT_TRUE(entering.is_guarding);
  EXPECT_FALSE(entering.is_exiting_guard);
  EXPECT_NEAR(entering.guard_pose_progress, 0.5F, 1.0e-6F);

  auto const exiting = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 3.0F,
      .previous_initialized = true,
      .previous_sample_time = 2.5F,
      .previous_guard_pose_progress = 0.75F,
      .stance = {.guard = false},
      .guard_enter_duration = 1.5F,
      .guard_exit_duration = 2.0F,
  });
  EXPECT_FALSE(exiting.is_guarding);
  EXPECT_TRUE(exiting.is_exiting_guard);
  EXPECT_NEAR(exiting.guard_pose_progress, 0.5F, 1.0e-6F);
}

TEST(AnimationCoreStateManifest, TheShellRisesAndFallsAtItsOwnPace) {
  auto const shell_targets = Animation::resolve_humanoid_stance_targets({
      .defensive_layout_amount = 1.4F,
  });
  EXPECT_FLOAT_EQ(shell_targets.shell, 1.0F);
  EXPECT_FLOAT_EQ(
      Animation::resolve_humanoid_stance_targets({
                                                     .defensive_layout_amount = 1.0F,
                                                     .action = {.is_dying = true},
                                                 })
          .shell,
      0.0F)
      << "a dying man lets his shield go";

  auto const first_seen = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 3.0F,
      .previous_initialized = false,
      .stance = {.shell = 1.0F},
      .shell_raise_duration = 1.0F,
      .shell_lower_duration = 1.0F,
  });
  EXPECT_FLOAT_EQ(first_seen.shell_pose_progress, 1.0F)
      << "a shell that already stands is shown standing, not rising again each "
         "time the camera finds it";

  auto const rising = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 1.25F,
      .previous_initialized = true,
      .previous_sample_time = 1.0F,
      .previous_shell_pose_progress = 0.2F,
      .stance = {.shell = 1.0F},
      .shell_raise_duration = 1.0F,
      .shell_lower_duration = 0.5F,
  });
  EXPECT_NEAR(rising.shell_pose_progress, 0.45F, 1.0e-6F)
      << "a layout that locks in one tick still takes its time on screen";

  auto const following = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 1.25F,
      .previous_initialized = true,
      .previous_sample_time = 1.0F,
      .previous_shell_pose_progress = 0.2F,
      .stance = {.shell = 0.3F},
      .shell_raise_duration = 1.0F,
      .shell_lower_duration = 0.5F,
  });
  EXPECT_NEAR(following.shell_pose_progress, 0.3F, 1.0e-6F)
      << "while the men are still closing up the shields follow them, no faster";

  auto const falling = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 1.25F,
      .previous_initialized = true,
      .previous_sample_time = 1.0F,
      .previous_shell_pose_progress = 1.0F,
      .stance = {.shell = 0.0F},
      .shell_raise_duration = 1.0F,
      .shell_lower_duration = 0.5F,
  });
  EXPECT_NEAR(falling.shell_pose_progress, 0.5F, 1.0e-6F)
      << "a released shell comes down over its own time instead of vanishing";
}

TEST(AnimationCoreStateManifest, PersistentHoldUsesGameplayAndVisualLimits) {
  auto const entering = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 1.75F,
      .previous_initialized = true,
      .previous_sample_time = 1.0F,
      .previous_hold_pose_progress = 0.25F,
      .stance =
          {
              .hold = true,
              .hold_entry_progress = 0.9F,
          },
      .hold_enter_duration = 1.5F,
      .hold_exit_duration = 2.0F,
  });
  EXPECT_TRUE(entering.is_in_hold_mode);
  EXPECT_FALSE(entering.is_exiting_hold);
  EXPECT_NEAR(entering.hold_pose_progress, 0.75F, 1.0e-6F);
  EXPECT_NEAR(entering.hold_entry_progress, 0.75F, 1.0e-6F);

  auto const exiting = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 3.0F,
      .previous_initialized = true,
      .previous_sample_time = 2.5F,
      .previous_hold_pose_progress = 0.75F,
      .stance = {.exiting_hold = true},
      .hold_enter_duration = 1.5F,
      .hold_exit_duration = 2.0F,
  });
  EXPECT_FALSE(exiting.is_in_hold_mode);
  EXPECT_TRUE(exiting.is_exiting_hold);
  EXPECT_NEAR(exiting.hold_pose_progress, 0.5F, 1.0e-6F);
  EXPECT_FLOAT_EQ(exiting.hold_entry_progress, 0.0F);
  EXPECT_NEAR(exiting.hold_exit_progress, 0.5F, 1.0e-6F);
}

TEST(AnimationCoreStateManifest, IdleDurationTracksInactiveTimeOnly) {
  auto const inactive = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 4.5F,
      .previous_initialized = true,
      .previous_sample_time = 3.0F,
      .previous_idle_duration = 2.0F,
      .is_active = false,
  });
  EXPECT_FLOAT_EQ(inactive.idle_duration, 3.5F);

  auto const active = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 4.5F,
      .previous_initialized = true,
      .previous_sample_time = 3.0F,
      .previous_idle_duration = 2.0F,
      .is_active = true,
  });
  EXPECT_FLOAT_EQ(active.idle_duration, 0.0F);
}

TEST(AnimationCoreStateManifest, TimeRegressionResetsPersistentPoseState) {
  auto const state = Animation::resolve_humanoid_persistent_stance_state({
      .sample_time = 1.0F,
      .previous_initialized = true,
      .previous_sample_time = 2.0F,
      .previous_idle_duration = 5.0F,
      .previous_guard_pose_progress = 1.0F,
      .previous_hold_pose_progress = 1.0F,
      .stance =
          {
              .hold = true,
              .hold_entry_progress = 1.0F,
              .guard = true,
          },
      .guard_enter_duration = 1.0F,
      .guard_exit_duration = 1.0F,
      .hold_enter_duration = 1.0F,
      .hold_exit_duration = 1.0F,
  });

  EXPECT_TRUE(state.initialized);
  EXPECT_FLOAT_EQ(state.last_sample_time, 1.0F);
  EXPECT_FLOAT_EQ(state.idle_duration, 0.0F);
  EXPECT_FLOAT_EQ(state.guard_pose_progress, 0.0F);
  EXPECT_FLOAT_EQ(state.hold_pose_progress, 0.0F);
}

TEST(AnimationCoreSelectionManifest, VariantTableOverrideUsesAnimationCorePolicy) {
  Animation::ArchetypeVariantTable table{};
  auto const idle_idx = static_cast<std::size_t>(Animation::PoseIntent::Idle);
  table.archetype_for_pose[idle_idx] = 7U;
  table.state_for_pose[idle_idx] = Animation::StateId::AttackSpear;

  auto const pose_override = Animation::resolve_archetype_variant_override({
      .table = &table,
      .pose_intent = Animation::PoseIntent::Idle,
      .seed = 12U,
  });
  EXPECT_TRUE(pose_override.changed());
  EXPECT_TRUE(pose_override.archetype_changed);
  EXPECT_TRUE(pose_override.state_changed);
  EXPECT_EQ(pose_override.archetype, 7U);
  EXPECT_EQ(pose_override.state, Animation::StateId::AttackSpear);

  table.variant_trigger_pose = Animation::PoseIntent::Count;
  table.variant_stride = 4U;
  table.variant_is_seed_based = true;
  table.archetype_for_variant[2] = 19U;
  table.state_for_variant[2] = Animation::StateId::Hold;

  std::uint32_t seed_for_variant_2 = 0U;
  for (; seed_for_variant_2 < 512U; ++seed_for_variant_2) {
    if (Animation::seeded_visual_variant_index(seed_for_variant_2, 4U) == 2U) {
      break;
    }
  }
  ASSERT_LT(seed_for_variant_2, 512U);

  auto const seeded_override = Animation::resolve_archetype_variant_override({
      .table = &table,
      .pose_intent = Animation::PoseIntent::Walk,
      .seed = seed_for_variant_2,
  });
  EXPECT_TRUE(seeded_override.changed());
  EXPECT_EQ(seeded_override.archetype, 19U);
  EXPECT_EQ(seeded_override.state, Animation::StateId::Hold);

  table.variant_is_seed_based = false;
  table.state_for_variant[3] = Animation::StateId::Cast;
  auto const hinted_override = Animation::resolve_archetype_variant_override({
      .table = &table,
      .pose_intent = Animation::PoseIntent::Walk,
      .variant_index_hint = 99U,
      .has_variant_index_hint = true,
  });
  EXPECT_TRUE(hinted_override.state_changed);
  EXPECT_EQ(hinted_override.state, Animation::StateId::Cast);
}

TEST(AnimationCoreSelectionManifest, CombatLayerPolicyOwnsBlendAndOverlayRules) {
  auto const moving_overlay = Animation::resolve_combat_playback_layer_policy({
      .has_authoritative_combat = true,
      .phase = Animation::CombatTransactionPhase::Strike,
      .phase_progress = 0.5F,
      .attack_emphasis = 1.0F,
      .moving = true,
      .action_state_differs_from_base = true,
  });
  EXPECT_TRUE(moving_overlay.use_base_selection);
  EXPECT_EQ(moving_overlay.upper_body_source, Animation::PlaybackLayerSource::Action);
  EXPECT_EQ(moving_overlay.full_body_source, Animation::PlaybackLayerSource::None);
  EXPECT_FALSE(moving_overlay.overlay_includes_legs);
  EXPECT_GT(moving_overlay.upper_body_weight, 0.7F);

  auto const rooted_overlay = Animation::resolve_combat_playback_layer_policy({
      .has_authoritative_combat = true,
      .phase = Animation::CombatTransactionPhase::Strike,
      .phase_progress = 0.5F,
      .attack_emphasis = 1.0F,
      .rooted_action = true,
      .action_state_differs_from_base = true,
  });
  EXPECT_TRUE(rooted_overlay.use_base_selection);
  EXPECT_EQ(rooted_overlay.upper_body_source, Animation::PlaybackLayerSource::Action);
  EXPECT_EQ(rooted_overlay.full_body_source, Animation::PlaybackLayerSource::None);
  EXPECT_TRUE(rooted_overlay.overlay_includes_legs);

  auto const held_overlay = Animation::resolve_combat_playback_layer_policy({
      .has_authoritative_combat = true,
      .phase = Animation::CombatTransactionPhase::Strike,
      .phase_progress = 0.5F,
      .attack_emphasis = 1.0F,
      .preserve_base_stance = true,
      .action_state_differs_from_base = true,
  });
  EXPECT_TRUE(held_overlay.use_base_selection);
  EXPECT_EQ(held_overlay.upper_body_source, Animation::PlaybackLayerSource::None);
  EXPECT_EQ(held_overlay.full_body_source, Animation::PlaybackLayerSource::None);

  auto const enter_blend = Animation::resolve_combat_playback_layer_policy({
      .has_authoritative_combat = true,
      .phase = Animation::CombatTransactionPhase::Anticipation,
      .phase_progress = 0.25F,
      .attack_emphasis = 1.0F,
      .selection_state_differs_from_base = true,
  });
  EXPECT_FALSE(enter_blend.use_base_selection);
  EXPECT_EQ(enter_blend.full_body_source, Animation::PlaybackLayerSource::Base);
  EXPECT_NEAR(enter_blend.full_body_weight, 1.0F - enter_blend.combat_weight, 1.0e-6F);

  auto const settled_exit = Animation::resolve_combat_playback_layer_policy({
      .has_authoritative_combat = true,
      .phase = Animation::CombatTransactionPhase::ExitBlend,
      .exit_blend_progress = 1.0F,
      .attack_emphasis = 1.0F,
  });
  EXPECT_TRUE(settled_exit.use_base_selection);
  EXPECT_EQ(settled_exit.full_body_source, Animation::PlaybackLayerSource::None);
  EXPECT_EQ(settled_exit.upper_body_source, Animation::PlaybackLayerSource::None);
}

TEST(HumanoidPrepare, AComboLinkFadesOutOfTheActionItInterrupted) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/combo_link_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  auto const& registry = ArchetypeRegistry::instance();
  auto const outgoing = registry.bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                           AnimationStateId::RpgSwordSlashRight);
  auto const incoming = registry.bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                           AnimationStateId::RpgSwordSlashLeft);
  ASSERT_NE(outgoing, incoming);

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.inputs.has_sword_attack_animation = true;
  anim.inputs.sword_attack_animation = Animation::SwordAttackAnimation::RpgSlashLeft;
  anim.inputs.has_authored_action_phase = true;
  anim.inputs.authored_action_phase = 0.05F;

  auto const without_link = resolve_humanoid_animation_selection(spec, anim, 7U);
  ASSERT_TRUE(without_link.clip_id.has_value());
  EXPECT_EQ(*without_link.clip_id, incoming);
  EXPECT_FALSE(without_link.full_body_blend.active())
      << "nothing to blend when no action was interrupted";

  auto linked = without_link;
  Render::Creature::Pipeline::blend_out_interrupted_clip(
      linked, outgoing, 0.82F, 0.75F);
  ASSERT_TRUE(linked.clip_id.has_value());
  EXPECT_EQ(*linked.clip_id, incoming) << "the incoming action still leads";
  ASSERT_TRUE(linked.full_body_blend.active())
      << "the interrupted action has to be blended out from under it";
  ASSERT_TRUE(linked.full_body_blend.clip_id.has_value());
  EXPECT_EQ(*linked.full_body_blend.clip_id, outgoing);
  EXPECT_FLOAT_EQ(linked.full_body_blend.phase, 0.82F)
      << "the outgoing clip is held at the phase it was cut on";
  EXPECT_FLOAT_EQ(linked.full_body_blend.weight, 0.75F);

  auto self_link = without_link;
  Render::Creature::Pipeline::blend_out_interrupted_clip(
      self_link, incoming, 0.82F, 0.75F);
  EXPECT_FALSE(self_link.full_body_blend.active());
}

TEST(HumanoidPrepare, HealingSelectionStillUsesIdleClipFamily) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/healing_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_healing = true;
  anim.inputs.healing_target_dx = 1.0F;
  anim.inputs.healing_target_dz = -0.25F;
  anim.gait.cycle_phase = 0.37F;
  anim.idle_breath_phase = 0.37F;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 11U);

  EXPECT_EQ(selection.pose.intent, Render::Creature::PoseIntent::Healing);
  EXPECT_EQ(selection.state, AnimationStateId::Idle);
  EXPECT_FLOAT_EQ(selection.phase, 0.37F);
  EXPECT_EQ(selection.clip_variant, 0U);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id,
            ArchetypeRegistry::instance().bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                                    AnimationStateId::Idle));
}

TEST(HumanoidPrepare, WalkingCarrierKeepsWalkLegsAndOverlaysCarryArms) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/resource_carry_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.time = 0.9F;
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.inputs.is_carrying_load = true;
  anim.gait.state = Render::GL::HumanoidMotionState::Walk;
  anim.gait.cycle_phase = 0.4F;
  anim.gait.locomotion_presence = 1.0F;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 13U);

  EXPECT_EQ(selection.state, AnimationStateId::Walk);
  ASSERT_TRUE(selection.upper_body_overlay.active());
  ASSERT_TRUE(selection.upper_body_overlay.clip_id.has_value());
  EXPECT_EQ(*selection.upper_body_overlay.clip_id,
            Animation::k_humanoid_resource_carry_clip);
  EXPECT_EQ(selection.upper_body_overlay.mode,
            Render::Creature::PlaybackLayerMode::UpperBodyOverlay);
}

TEST(HumanoidPrepare, HitReactionSelectionPlaysTheReactionClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/hit_reaction_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_hit_reacting = true;
  anim.inputs.hit_reaction_intensity = 0.8F;
  anim.gait.cycle_phase = 0.61F;
  anim.idle_breath_phase = 0.61F;

  anim.inputs.hit_reaction_progress = 0.35F;
  anim.inputs.hit_reaction_kind = Engine::Core::HitReactionKind::Flinch;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 19U);

  EXPECT_EQ(selection.pose.intent, Render::Creature::PoseIntent::HitReaction);
  EXPECT_EQ(selection.state, AnimationStateId::Idle);
  EXPECT_FLOAT_EQ(selection.phase, 0.35F)
      << "a reaction clip plays on the reaction's own progress";
  EXPECT_EQ(selection.clip_variant, 0U);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id, Animation::k_humanoid_react_flinch_clip);

  anim.inputs.hit_reaction_kind = Engine::Core::HitReactionKind::Block;
  auto const block = resolve_humanoid_animation_selection(spec, anim, 19U);
  ASSERT_TRUE(block.clip_id.has_value());
  EXPECT_EQ(*block.clip_id, Animation::k_humanoid_react_block_clip);

  anim.inputs.is_guarding = true;
  anim.inputs.guard_pose_progress = 1.0F;
  anim.inputs.is_commander = true;
  auto const on_guard = resolve_humanoid_animation_selection(spec, anim, 19U);
  EXPECT_EQ(on_guard.clip_id, Animation::k_humanoid_guard_struck_clip)
      << "the blow goes into the guard he already has up";
  anim.inputs.is_commander = false;
  anim.inputs.is_guarding = false;
  anim.inputs.guard_pose_progress = 0.0F;

  anim.inputs.hit_reaction_kind = Engine::Core::HitReactionKind::Stagger;
  auto const stagger = resolve_humanoid_animation_selection(spec, anim, 19U);
  ASSERT_TRUE(stagger.clip_id.has_value());
  EXPECT_EQ(*stagger.clip_id, Animation::k_humanoid_react_stagger_clip);

  anim.inputs.is_mounted = true;
  auto const mounted = resolve_humanoid_animation_selection(spec, anim, 19U);
  ASSERT_TRUE(mounted.clip_id.has_value());
  EXPECT_NE(*mounted.clip_id, Animation::k_humanoid_react_stagger_clip)
      << "riders keep the saddle pose through a hit";
}

TEST(HumanoidPrepare, VariantTableOverrideRecomputesPhaseAndClipVariant) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::ArchetypeVariantTable;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  static const ArchetypeVariantTable k_variant_table = [] {
    ArchetypeVariantTable table{};
    table.state_for_pose[static_cast<std::size_t>(Render::Creature::PoseIntent::Idle)] =
        AnimationStateId::Hold;
    return table;
  }();

  UnitVisualSpec baseline_spec{};
  baseline_spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  baseline_spec.debug_name = "tests/selection_baseline";
  baseline_spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  UnitVisualSpec override_spec = baseline_spec;
  override_spec.debug_name = "tests/selection_override";
  override_spec.animation_manifest.variant_table = &k_variant_table;

  Render::GL::HumanoidAnimationContext anim{};
  anim.ambient_idle_type = Render::GL::AmbientIdleType::Jump;
  anim.ambient_idle_phase = 0.5F;

  anim.ambient_idle_blend = 1.0F;

  auto const baseline = resolve_humanoid_animation_selection(baseline_spec, anim, 5U);
  auto const override = resolve_humanoid_animation_selection(override_spec, anim, 5U);

  EXPECT_EQ(baseline.pose.intent, Render::Creature::PoseIntent::Idle);
  EXPECT_EQ(baseline.state, AnimationStateId::Idle);
  EXPECT_FLOAT_EQ(baseline.phase, 0.5F);
  EXPECT_EQ(baseline.clip_variant,
            Render::GL::ambient_idle_clip_variant(Render::GL::AmbientIdleType::Jump));

  EXPECT_TRUE(override.variant_table_changed);
  EXPECT_EQ(override.pose.intent, Render::Creature::PoseIntent::Idle);
  EXPECT_EQ(override.state, AnimationStateId::Hold);
  EXPECT_FLOAT_EQ(override.phase, 0.0F);
  EXPECT_EQ(override.clip_variant, 0U);
  ASSERT_TRUE(override.clip_id.has_value());
  EXPECT_EQ(*override.clip_id,
            ArchetypeRegistry::instance().bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                                    AnimationStateId::Hold));
}

TEST(HumanoidPrepare, VariantTableCanUseFacialHairStyleIndexForOverrides) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::ArchetypeVariantTable;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  static const ArchetypeVariantTable k_variant_table = [] {
    ArchetypeVariantTable table{};
    table.variant_trigger_pose = Render::Creature::PoseIntent::Idle;
    table.variant_stride = 4;
    table.variant_is_seed_based = false;
    table.state_for_variant[3] = AnimationStateId::Hold;
    return table;
  }();

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/facial_hair_variant_override";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;
  spec.animation_manifest.variant_table = &k_variant_table;

  Render::GL::HumanoidAnimationContext const anim{};
  Render::GL::HumanoidVariant variant{};
  variant.facial_hair.style = Render::GL::FacialHairStyle::FullBeard;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 7U, &variant);

  EXPECT_TRUE(selection.variant_table_changed);
  EXPECT_EQ(selection.pose.intent, Render::Creature::PoseIntent::Idle);
  EXPECT_EQ(selection.state, AnimationStateId::Hold);
  EXPECT_EQ(selection.clip_variant, 0U);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id,
            ArchetypeRegistry::instance().bpat_clip(ArchetypeRegistry::k_humanoid_base,
                                                    AnimationStateId::Hold));
}

TEST(HumanoidPrepare, MovingCombatSelectionProducesUpperBodyOverlay) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/moving_overlay_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.gait.cycle_phase = 0.21F;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.prioritize_action_over_locomotion = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.phase = CombatVisualTransactionPhase::Strike;
  anim.inputs.combat_visual.phase_progress = 0.5F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Sword;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 29U);

  EXPECT_EQ(selection.state, AnimationStateId::Walk);
  EXPECT_TRUE(selection.upper_body_overlay.active());
  EXPECT_EQ(selection.upper_body_overlay.mode, PlaybackLayerMode::UpperBodyOverlay);
  EXPECT_NE(selection.upper_body_overlay.state, selection.state);
  EXPECT_GT(selection.upper_body_overlay.weight, 0.7F);
}

TEST(HumanoidPrepare, APhaseWithoutAGaitSamplePreservesTheRequestedStride) {
  using Animation::StateId;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  for (auto movement :
       {Animation::MovementState::Walk, Animation::MovementState::Run}) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.movement_state = movement;
    anim.gait.cycle_phase = 0.42F;
    anim.idle_breath_phase = 0.81F;
    auto const requested = resolve_humanoid_animation_selection(spec, anim, 7U);
    EXPECT_EQ(requested.state, Animation::state_for_movement(movement));
    EXPECT_FLOAT_EQ(requested.phase, anim.gait.cycle_phase);

    anim.gait.cycle_time = 1.3F;
    auto const stopped = resolve_humanoid_animation_selection(spec, anim, 7U);
    EXPECT_EQ(stopped.state, StateId::Idle);
    EXPECT_FLOAT_EQ(stopped.phase, anim.idle_breath_phase);
  }
}

TEST(HumanoidPrepare, SideStepsKeepTheirPhaseFromTheFirstStepThroughAChangeOfPace) {
  using Animation::StateId;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.visual_movement.facing_independent_of_travel = true;
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.gait.turn_amount = -1.0F;
  anim.gait.cycle_phase = 0.37F;
  anim.idle_breath_phase = 0.81F;

  for (float presence : {0.49F, 0.51F, 1.0F}) {
    anim.gait.locomotion_presence = presence;
    auto const step = resolve_humanoid_animation_selection(spec, anim, 29U);
    EXPECT_EQ(step.clip_id, Animation::k_humanoid_walk_strafe_left_clip);
    EXPECT_EQ(step.pose.motion_state, Animation::HumanoidMotionState::Walk);
    EXPECT_FLOAT_EQ(step.phase, anim.gait.cycle_phase);
    EXPECT_NEAR(step.full_body_blend.weight, 1.0F - presence, 1.0e-5F);
    if (presence < 1.0F) {
      EXPECT_EQ(step.full_body_blend.state, StateId::Idle);
      EXPECT_FLOAT_EQ(step.full_body_blend.phase, anim.idle_breath_phase);
    }
  }

  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Run;
  anim.gait.run_presence = 0.65F;
  auto const faster = resolve_humanoid_animation_selection(spec, anim, 29U);
  EXPECT_EQ(faster.state, StateId::RunStrafeLeft);
  EXPECT_EQ(faster.pose.motion_state, Animation::HumanoidMotionState::Run);
  EXPECT_EQ(faster.full_body_blend.state, StateId::WalkStrafeLeft);
  EXPECT_FLOAT_EQ(faster.phase, anim.gait.cycle_phase);
  EXPECT_FLOAT_EQ(faster.full_body_blend.phase, faster.phase);
  EXPECT_NEAR(faster.full_body_blend.weight, 0.35F, 1.0e-5F);
}

TEST(HumanoidPrepare, TracedBlowKeepsItsHandPathWhileTheFeetStep) {
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::MovementAnimationState;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/traced_blow_selection";
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;

  // The simulation traces this blow from the right-slash clip on the action's
  // own clock. A hand drawn from anything else lands the blow somewhere the
  // player did not see it go.
  auto drawn_while = [&](MovementAnimationState feet,
                         CombatVisualTransactionPhase phase,
                         bool direct = false,
                         bool reverse = false,
                         float lateral = -0.85F,
                         float run_share = 1.0F) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.gait.reverse_gait = reverse;
    anim.inputs.movement_state = feet;
    anim.inputs.visual_movement.facing_independent_of_travel = direct;
    anim.gait.locomotion_presence = direct ? 1.0F : 0.0F;
    anim.gait.run_presence =
        Render::Creature::is_running_animation(feet) ? run_share : 0.0F;
    anim.gait.turn_amount = direct ? lateral : 0.0F;
    anim.inputs.is_attacking = true;
    anim.inputs.is_melee = true;
    anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
    anim.inputs.has_sword_attack_animation = true;
    anim.inputs.sword_attack_animation = Animation::SwordAttackAnimation::RpgSlashRight;
    anim.inputs.has_authored_action_phase = true;
    anim.inputs.authored_action_phase =
        phase == CombatVisualTransactionPhase::Strike ? 0.45F : 0.87F;
    anim.inputs.has_authored_action_clip = true;
    anim.inputs.authored_action_clip = Animation::k_humanoid_rpg_sword_slash_right_clip;
    anim.gait.cycle_phase = 0.21F;
    anim.inputs.combat_visual.authoritative = true;
    anim.inputs.combat_visual.active = true;
    anim.inputs.combat_visual.prioritize_action_over_locomotion = true;
    anim.inputs.combat_visual.is_melee = true;
    anim.inputs.combat_visual.phase = phase;
    anim.inputs.combat_visual.phase_progress = 0.5F;
    anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Sword;
    EXPECT_TRUE(anim.inputs.action_owns_the_body());
    return resolve_humanoid_animation_selection(spec, anim, 29U);
  };

  auto const strike = CombatVisualTransactionPhase::Strike;
  auto const standing = drawn_while(MovementAnimationState::Idle, strike);
  auto const walking = drawn_while(MovementAnimationState::Walk, strike);

  auto const strafing = drawn_while(MovementAnimationState::Walk, strike, true);
  EXPECT_EQ(strafing.clip_id, standing.clip_id);
  EXPECT_FLOAT_EQ(strafing.phase, standing.phase);
  ASSERT_TRUE(strafing.upper_body_overlay.active());
  EXPECT_EQ(strafing.upper_body_overlay.mode,
            Render::Creature::PlaybackLayerMode::LegsOverlay);
  EXPECT_EQ(strafing.upper_body_overlay.state,
            Render::Creature::AnimationStateId::WalkStrafeLeft);
  EXPECT_FLOAT_EQ(strafing.upper_body_overlay.phase, 0.21F);
  auto const retreat = drawn_while(MovementAnimationState::Walk, strike, true, true);
  EXPECT_EQ(retreat.upper_body_overlay.state,
            Render::Creature::AnimationStateId::WalkStrafeRight);
  EXPECT_EQ(retreat.clip_id, standing.clip_id);
  EXPECT_FLOAT_EQ(retreat.phase, standing.phase);

  auto const diagonal =
      drawn_while(MovementAnimationState::Walk, strike, true, false, -0.49F);
  auto const side =
      drawn_while(MovementAnimationState::Walk, strike, true, false, -0.51F);
  ASSERT_TRUE(diagonal.upper_body_overlay.active());
  ASSERT_TRUE(side.upper_body_overlay.active());
  EXPECT_EQ(diagonal.upper_body_overlay.stride_blend.direction.clip_id,
            side.upper_body_overlay.clip_id);
  EXPECT_EQ(side.upper_body_overlay.stride_blend.direction.clip_id,
            diagonal.upper_body_overlay.clip_id);
  EXPECT_NEAR(
      diagonal.upper_body_overlay.stride_blend.direction_weight, 0.49F, 0.0001F);
  EXPECT_NEAR(side.upper_body_overlay.stride_blend.direction_weight, 0.49F, 0.0001F);

  for (float run : {0.49F, 0.51F}) {
    using State = Render::Creature::AnimationStateId;
    auto const changing =
        drawn_while(MovementAnimationState::Run, strike, true, false, -0.5F, run);
    auto const& legs = changing.upper_body_overlay;
    auto const& mix = legs.stride_blend;
    EXPECT_EQ(legs.state, run < 0.5F ? State::Walk : State::Run);
    EXPECT_EQ(mix.direction.state,
              run < 0.5F ? State::WalkStrafeLeft : State::RunStrafeLeft);
    EXPECT_EQ(mix.pace.state, run < 0.5F ? State::Run : State::Walk);
    EXPECT_EQ(mix.pace_direction.state,
              run < 0.5F ? State::RunStrafeLeft : State::WalkStrafeLeft);
    EXPECT_FLOAT_EQ(mix.direction_weight, 0.5F);
    EXPECT_NEAR(mix.pace_weight, 0.49F, 1.0e-5F);
    EXPECT_FLOAT_EQ(changing.phase, standing.phase);
  }

  ASSERT_TRUE(walking.clip_id.has_value());
  EXPECT_EQ(*walking.clip_id, Animation::k_humanoid_rpg_sword_slash_right_clip);
  EXPECT_FALSE(walking.upper_body_overlay.active())
      << "the blow is not an overlay on a walk: the walk moves the hand";
  ASSERT_TRUE(standing.clip_id.has_value());
  EXPECT_EQ(*standing.clip_id, *walking.clip_id);
  EXPECT_EQ(standing.state, walking.state)
      << "feet that stop mid-swing must not start a new picture to ease into";
  EXPECT_EQ(standing.full_body_blend.active(), walking.full_body_blend.active());

  for (auto const phase : {CombatVisualTransactionPhase::Recover,
                           CombatVisualTransactionPhase::ExitBlend}) {
    auto const recovery = drawn_while(MovementAnimationState::Run, phase, true);
    EXPECT_EQ(recovery.clip_id, standing.clip_id);
    ASSERT_TRUE(recovery.upper_body_overlay.active());
    EXPECT_EQ(recovery.upper_body_overlay.state,
              Render::Creature::AnimationStateId::RunStrafeLeft);
    EXPECT_FLOAT_EQ(recovery.phase, 0.87F);
    EXPECT_FLOAT_EQ(recovery.upper_body_overlay.phase, 0.21F);
    EXPECT_FALSE(
        drawn_while(MovementAnimationState::Idle, phase).upper_body_overlay.active());
  }
}

// Walking used to win over everything his arms did: a player who struck a man on the
// move saw nothing of it, and his own guard only came up once he stood still.
TEST(HumanoidPrepare, UnderAPlayersHandTheArmsDoWalkingWhatTheyDoStanding) {
  using Render::Creature::MovementAnimationState;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::GL::AnimationInputs;

  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/arms_and_feet_apart";
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  spec.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;

  auto const drawn = [&](MovementAnimationState feet, void (*does)(AnimationInputs&)) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.movement_state = feet;
    anim.inputs.visual_movement.facing_independent_of_travel = true;
    bool const goes = Render::Creature::is_moving_animation(feet);
    anim.gait.locomotion_presence = goes ? 1.0F : 0.0F;
    anim.gait.run_presence = Render::Creature::is_running_animation(feet) ? 1.0F : 0.0F;
    anim.gait.cycle_phase = 0.21F;
    does(anim.inputs);
    return resolve_humanoid_animation_selection(spec, anim, 29U);
  };
  auto const guards = [](AnimationInputs& in) {
    in.is_guarding = true;
    in.guard_pose_progress = 1.0F;
  };
  auto const is_struck = [](AnimationInputs& in) {
    in.is_hit_reacting = true;
    in.hit_reaction_kind = Engine::Core::HitReactionKind::Flinch;
    in.hit_reaction_progress = 0.3F;
    in.hit_reaction_intensity = 1.0F;
  };
  auto const dodges = [](AnimationInputs& in) {
    in.is_hit_reacting = true;
    in.hit_reaction_kind = Engine::Core::HitReactionKind::Evade;
    in.hit_reaction_progress = 0.3F;
    in.hit_reaction_intensity = 1.0F;
  };
  auto const is_ready = [](AnimationInputs& in) {
    in.in_direct_fight = true;
  };

  auto const walk = MovementAnimationState::Walk;
  auto const idle = drawn(MovementAnimationState::Idle, [](AnimationInputs&) {});
  for (auto const does : {+guards, +is_struck, +is_ready}) {
    auto const standing = drawn(MovementAnimationState::Idle, does);
    auto const walking = drawn(walk, does);
    EXPECT_NE(standing.clip_id, idle.clip_id);
    EXPECT_EQ(walking.clip_id, standing.clip_id);
    EXPECT_FLOAT_EQ(walking.phase, standing.phase);
    ASSERT_TRUE(walking.upper_body_overlay.active());
    EXPECT_EQ(walking.upper_body_overlay.mode, PlaybackLayerMode::LegsOverlay);
    EXPECT_FLOAT_EQ(walking.upper_body_overlay.phase, 0.21F);
  }
  auto const stepping_aside = drawn(walk, dodges);
  EXPECT_NE(stepping_aside.upper_body_overlay.mode, PlaybackLayerMode::LegsOverlay)
      << "a dodge takes the legs along";
  EXPECT_EQ(drawn(MovementAnimationState::Run, is_ready).clip_id,
            drawn(MovementAnimationState::Run, [](AnimationInputs&) {}).clip_id)
      << "a man who runs swings his arms";
}

// The saddle has his hips and his legs. What he does with the rest is what he would do
// on his feet, and only his hands' rest is another one: they hold the reins.
TEST(HumanoidPrepare, InTheSaddleTheArmsDoWhatTheyDoOnFoot) {
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::GL::AnimationInputs;

  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/arms_and_saddle_apart";
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  spec.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;

  auto const drawn = [&](bool astride, float gallop, void (*does)(AnimationInputs&)) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.astride = astride;
    anim.inputs.off_his_feet = astride;
    anim.inputs.visual_movement.facing_independent_of_travel = true;
    anim.gait.run_presence = gallop;
    anim.gait.cycle_phase = 0.21F;
    does(anim.inputs);
    return resolve_humanoid_animation_selection(spec, anim, 29U);
  };
  auto const rests = [](AnimationInputs&) {
  };
  auto const guards = [](AnimationInputs& in) {
    in.is_guarding = true;
    in.guard_pose_progress = 1.0F;
  };
  auto const is_struck = [](AnimationInputs& in) {
    in.is_hit_reacting = true;
    in.hit_reaction_kind = Engine::Core::HitReactionKind::Flinch;
    in.hit_reaction_progress = 0.3F;
    in.hit_reaction_intensity = 1.0F;
  };

  for (auto const does : {+rests, +guards, +is_struck}) {
    for (float const gallop : {0.0F, 1.0F}) {
      auto const legs = drawn(true, gallop, does).upper_body_overlay;
      ASSERT_TRUE(legs.active());
      EXPECT_EQ(legs.mode, PlaybackLayerMode::SeatOverlay);
      EXPECT_EQ(legs.clip_id, Animation::k_humanoid_astride_idle_clip);
      EXPECT_FLOAT_EQ(legs.weight, 1.0F);
    }
  }
  for (auto const does : {+guards, +is_struck}) {
    EXPECT_EQ(drawn(true, 0.0F, does).clip_id, drawn(false, 0.0F, does).clip_id);
    EXPECT_EQ(drawn(true, 1.0F, does).clip_id, drawn(false, 0.0F, does).clip_id)
        << "a gallop does not take the shield out of his hand";
  }
  auto const easy = drawn(true, 0.0F, rests);
  EXPECT_EQ(easy.clip_id, Animation::k_humanoid_astride_idle_clip);
  EXPECT_FLOAT_EQ(easy.full_body_blend.weight, 0.0F);
  auto const hard = drawn(true, 1.0F, rests);
  EXPECT_EQ(hard.clip_id, Animation::k_humanoid_astride_idle_clip)
      << "the pace changes the blend and not the clip, so nothing starts anew";
  EXPECT_EQ(hard.full_body_blend.clip_id, Animation::k_humanoid_astride_gallop_clip);
  EXPECT_FLOAT_EQ(hard.full_body_blend.weight, 1.0F);
  EXPECT_FLOAT_EQ(hard.full_body_blend.phase, 0.21F) << "he goes with the stride";
}

TEST(HumanoidPrepare, BothDefensiveDoctrinesUseBakedUpperBodyPosesWhileWalking) {
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/defensive_layout_overlay";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  auto overlay_clip_for = [&](Render::GL::ShieldFormationPose pose, float amount) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
    anim.inputs.is_guarding = true;
    anim.inputs.guard_pose_progress = 1.0F;
    anim.inputs.defensive_layout_amount = amount;
    anim.inputs.shield_formation_pose = pose;
    anim.gait.cycle_phase = 0.35F;
    auto const selection = resolve_humanoid_animation_selection(spec, anim, 29U);
    EXPECT_TRUE(selection.upper_body_overlay.active());
    EXPECT_EQ(selection.upper_body_overlay.mode, PlaybackLayerMode::UpperBodyOverlay);
    EXPECT_NEAR(selection.upper_body_overlay.weight, amount, 1.e-5F);
    return selection.upper_body_overlay.clip_id;
  };

  using Pose = Render::GL::ShieldFormationPose;
  for (float amount : {0.01F, 0.49F, 0.50F, 0.51F, 0.9F, 1.0F}) {
    EXPECT_EQ(overlay_clip_for(Pose::RomanTop, amount),
              Animation::k_humanoid_testudo_top_clip);
    EXPECT_EQ(overlay_clip_for(Pose::CarthageFront, amount),
              Animation::k_humanoid_carthage_shield_wall_front_clip);
    EXPECT_EQ(overlay_clip_for(Pose::CarthageLeft, amount),
              Animation::k_humanoid_carthage_shield_wall_left_clip);
  }
}

TEST(HumanoidPrepare, ShieldGuardEasesInAndOutWhileStandingAndStepping) {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  UnitVisualSpec spec{};
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;
  spec.creature_asset_id = k_humanoid_sword_asset;
  for (bool lowering : {false, true}) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.is_guarding = !lowering;
    anim.inputs.is_exiting_guard = lowering;
    anim.inputs.guard_pose_progress = 0.5F;
    auto const standing = resolve_humanoid_animation_selection(spec, anim, 29U);
    EXPECT_TRUE(standing.full_body_blend.active());
    EXPECT_EQ(standing.full_body_blend.clip_id, Animation::k_humanoid_hold_clip);
    EXPECT_NEAR(standing.full_body_blend.weight, 0.5F, 1.e-5F);
    anim.inputs.movement_state = MovementAnimationState::Walk;
    anim.gait.locomotion_presence = 1.0F;
    anim.gait.state = Render::GL::HumanoidMotionState::Walk;
    anim.inputs.visual_movement.measured_from_ground = true;
    auto const walking = resolve_humanoid_animation_selection(spec, anim, 29U);
    EXPECT_TRUE(walking.upper_body_overlay.active());
    EXPECT_EQ(walking.upper_body_overlay.mode, PlaybackLayerMode::ArmsOverlay);
    EXPECT_EQ(walking.upper_body_overlay.clip_id, Animation::k_humanoid_hold_clip);
    EXPECT_NEAR(walking.upper_body_overlay.weight, 0.5F, 1.e-5F);
  }
}

TEST(HumanoidPrepare, AManStruckUnderHisShieldStaysInTheShell) {
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/defensive_layout_hit";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_guarding = true;
  anim.inputs.guard_pose_progress = 1.0F;
  anim.inputs.defensive_layout_amount = 1.0F;
  anim.inputs.shield_formation_pose = Render::GL::ShieldFormationPose::RomanTop;
  auto const steady = resolve_humanoid_animation_selection(spec, anim, 29U);
  ASSERT_TRUE(steady.clip_id.has_value());
  EXPECT_EQ(*steady.clip_id, Animation::k_humanoid_testudo_top_clip);
  EXPECT_FALSE(steady.upper_body_overlay.active());
  EXPECT_FALSE(steady.full_body_blend.active());

  anim.inputs.is_hit_reacting = true;
  anim.inputs.hit_reaction_intensity = 0.8F;
  anim.inputs.hit_reaction_progress = 0.3F;
  auto const struck = resolve_humanoid_animation_selection(spec, anim, 29U);
  ASSERT_TRUE(struck.clip_id.has_value());
  EXPECT_EQ(*struck.clip_id, Animation::k_humanoid_testudo_top_clip)
      << "an arrow on the roof used to drop the man to his standing idle for the "
         "length of the flinch, so men kept popping up out of the testudo";
  EXPECT_FALSE(struck.upper_body_overlay.active());
  EXPECT_FALSE(struck.full_body_blend.active());
}

TEST(HumanoidPrepare, AHalfRaisedShellBlendsTowardItsPoseInsteadOfSnapping) {
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/defensive_layout_rise";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  auto const standing_at = [&](float amount) {
    Render::GL::HumanoidAnimationContext anim{};
    anim.inputs.is_guarding = true;
    anim.inputs.guard_pose_progress = 1.0F;
    anim.inputs.defensive_layout_amount = amount;
    anim.inputs.shield_formation_pose = Render::GL::ShieldFormationPose::RomanTop;
    return resolve_humanoid_animation_selection(spec, anim, 29U);
  };

  auto const rising = standing_at(0.4F);
  ASSERT_TRUE(rising.clip_id.has_value());
  EXPECT_NE(*rising.clip_id, Animation::k_humanoid_testudo_top_clip)
      << "he still stands in his guard underneath";
  ASSERT_TRUE(rising.full_body_blend.active());
  EXPECT_EQ(rising.full_body_blend.mode, PlaybackLayerMode::FullBodyBlend);
  ASSERT_TRUE(rising.full_body_blend.clip_id.has_value());
  EXPECT_EQ(*rising.full_body_blend.clip_id, Animation::k_humanoid_testudo_top_clip);
  EXPECT_NEAR(rising.full_body_blend.weight, 0.4F, 1.0e-5F)
      << "the shell pose arrives with the amount, so ranks can go up in turn";

  auto const formed = standing_at(1.0F);
  ASSERT_TRUE(formed.clip_id.has_value());
  EXPECT_EQ(*formed.clip_id, Animation::k_humanoid_testudo_top_clip);
  EXPECT_FALSE(formed.full_body_blend.active());

  auto const at_ease = standing_at(0.0F);
  EXPECT_FALSE(at_ease.full_body_blend.active())
      << "no shell, no shell pose: a guard without one is only a guard";
}

TEST(HumanoidPrepare, HeldSpearCombatPlaysTheKneelingThrustClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/held_spear_overlay";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_in_hold_mode = true;
  anim.inputs.hold_entry_progress = 1.0F;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.phase = CombatVisualTransactionPhase::Strike;
  anim.inputs.combat_visual.phase_progress = 0.5F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Spear;
  anim.attack_phase = 0.44F;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 41U);

  EXPECT_EQ(selection.state, AnimationStateId::AttackMelee);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id, Animation::k_humanoid_hold_spear_attack_clip);
  EXPECT_FLOAT_EQ(selection.phase, 0.44F);

  // In a melee the thrust plays over the kneel, legs included.
  anim.inputs.is_in_melee_lock = true;
  auto const locked = resolve_humanoid_animation_selection(spec, anim, 41U);
  EXPECT_EQ(locked.state, AnimationStateId::Hold);
  ASSERT_TRUE(locked.upper_body_overlay.active());
  EXPECT_EQ(locked.upper_body_overlay.mode,
            Render::Creature::PlaybackLayerMode::UpperBodyAndLegsOverlay);
}

TEST(HumanoidPrepare, KneelingSoldierRisesAndSinksOverHisStride) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/held_step";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_in_hold_mode = true;
  anim.inputs.hold_entry_progress = 1.0F;
  anim.inputs.visual_movement.measured_from_ground = true;
  anim.gait.locomotion_presence = 0.2F;

  auto const kneeling = resolve_humanoid_animation_selection(spec, anim, 41U);
  EXPECT_EQ(kneeling.state, AnimationStateId::Hold);
  EXPECT_EQ(kneeling.full_body_blend.state, AnimationStateId::Walk);
  EXPECT_FLOAT_EQ(kneeling.full_body_blend.weight, 0.2F);

  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  auto const stepping = resolve_humanoid_animation_selection(spec, anim, 41U);
  EXPECT_EQ(stepping.state, AnimationStateId::Walk);
  EXPECT_EQ(stepping.full_body_blend.state, AnimationStateId::Hold);
  EXPECT_FLOAT_EQ(stepping.full_body_blend.weight, 0.8F);

  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Idle;
  anim.gait.locomotion_presence = 0.0F;
  EXPECT_FALSE(
      resolve_humanoid_animation_selection(spec, anim, 41U).full_body_blend.active());
}

TEST(HumanoidPrepare, HeldBowCombatPlaysTheKneelingDrawClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/held_bow_overlay";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_in_hold_mode = true;
  anim.inputs.hold_entry_progress = 1.0F;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = false;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Bow;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.is_melee = false;
  anim.inputs.combat_visual.phase = CombatVisualTransactionPhase::Strike;
  anim.inputs.combat_visual.phase_progress = 0.5F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Bow;
  anim.attack_phase = 0.52F;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 43U);

  EXPECT_EQ(selection.state, AnimationStateId::AttackRanged);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id, Animation::k_humanoid_hold_bow_attack_clip);
  EXPECT_FLOAT_EQ(selection.phase, 0.52F);
  EXPECT_FALSE(selection.upper_body_overlay.active());
}

TEST(HumanoidPrepare, StationaryFormationMeleeStepsInsideTheAttackPose) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/rooted_formation_melee";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Idle;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.is_in_melee_lock = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.prioritize_action_over_locomotion = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.phase = CombatVisualTransactionPhase::Strike;
  anim.inputs.combat_visual.phase_progress = 0.5F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Spear;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 41U);

  EXPECT_EQ(selection.state, AnimationStateId::Idle);
  EXPECT_FALSE(selection.full_body_blend.active());
  ASSERT_TRUE(selection.upper_body_overlay.active());
  EXPECT_EQ(selection.upper_body_overlay.mode,
            PlaybackLayerMode::UpperBodyAndLegsOverlay);
  EXPECT_EQ(selection.upper_body_overlay.state, AnimationStateId::AttackSpear);
  EXPECT_GT(selection.upper_body_overlay.weight, 0.7F);
}

TEST(HumanoidPrepare, AStrikingSoldierWhoIsShovedWalksUnderHisSwing) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/stepping_formation_melee";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.inputs.visual_movement.measured_from_ground = true;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.is_in_melee_lock = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.prioritize_action_over_locomotion = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Spear;
  anim.gait.locomotion_presence = 0.3F;

  for (auto const phase :
       {CombatVisualTransactionPhase::Strike, CombatVisualTransactionPhase::Recover}) {
    anim.inputs.combat_visual.phase = phase;
    anim.inputs.combat_visual.phase_progress = 0.5F;
    auto const selection = resolve_humanoid_animation_selection(spec, anim, 41U);

    EXPECT_EQ(selection.state, AnimationStateId::Walk)
        << "the legs follow the ground whatever the arms are doing";
    ASSERT_TRUE(selection.upper_body_overlay.active());
    EXPECT_EQ(selection.upper_body_overlay.mode, PlaybackLayerMode::UpperBodyOverlay);
    EXPECT_EQ(selection.upper_body_overlay.state, AnimationStateId::AttackSpear);
    ASSERT_TRUE(selection.full_body_blend.active())
        << "a shuffle is a short stride: the walk is blended with the stance";
    EXPECT_NEAR(selection.full_body_blend.weight, 0.7F, 0.01F);
    EXPECT_EQ(selection.full_body_blend.clip_id,
              Animation::k_humanoid_combat_ready_clip);
  }
}

TEST(HumanoidPrepare, AReadySoldierWhoIsShovedStepsWithHisWeaponUp) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/stepping_formation_ready";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.inputs.visual_movement.measured_from_ground = true;
  anim.inputs.is_melee = true;
  anim.inputs.is_in_melee_lock = true;
  anim.gait.locomotion_presence = 1.0F;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 41U);
  EXPECT_EQ(selection.state, AnimationStateId::Walk);
  ASSERT_TRUE(selection.upper_body_overlay.active());
  // Arms only: the spine and chest keep the walk's counter-rotation of the pelvis.
  EXPECT_EQ(selection.upper_body_overlay.mode, PlaybackLayerMode::ArmsOverlay);
  EXPECT_EQ(selection.upper_body_overlay.clip_id,
            Animation::k_humanoid_combat_ready_clip);

  anim.inputs.is_guarding = true;
  anim.inputs.guard_pose_progress = 1.0F;
  auto const guard = resolve_humanoid_animation_selection(spec, anim, 41U);
  EXPECT_EQ(guard.state, AnimationStateId::Walk);
  ASSERT_TRUE(guard.upper_body_overlay.active());
  EXPECT_EQ(guard.upper_body_overlay.mode, PlaybackLayerMode::ArmsOverlay);
  EXPECT_EQ(guard.upper_body_overlay.state, AnimationStateId::Hold);
  EXPECT_EQ(guard.upper_body_overlay.clip_id, Animation::k_humanoid_hold_clip);
  anim.inputs.is_commander = true;
  EXPECT_EQ(
      resolve_humanoid_animation_selection(spec, anim, 41U).upper_body_overlay.clip_id,
      Animation::k_humanoid_guard_clip)
      << "one man alone covers himself with his whole body";
  anim.inputs.is_commander = false;
  anim.inputs.is_guarding = false;
  anim.inputs.guard_pose_progress = 0.0F;

  anim.inputs.visual_movement.measured_from_ground = false;
  auto const unmeasured = resolve_humanoid_animation_selection(spec, anim, 41U);
  EXPECT_FALSE(unmeasured.upper_body_overlay.active())
      << "only a measured step is trusted inside a melee lock";
}

class MotionProbeSubmitter : public CountingSubmitter {
public:
  std::vector<QMatrix4x4> bones;

  void rigged(const Render::GL::RiggedCreatureCmd& cmd) override {
    auto const bind = Render::Humanoid::humanoid_bind_palette();
    bones.clear();
    for (std::size_t b = 0; b < std::min<std::size_t>(cmd.bone_count, bind.size());
         ++b) {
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
};

TEST(HumanoidMotionQuality, ASteppingStrikeKeepsTheGaitsFootHeightAndLegLengths) {
  using namespace Render::Creature;
  using Bone = Render::Humanoid::HumanoidBone;
  using HP = Render::GL::HumanProportions;
  using State = AnimationStateId;
  Pipeline::CreaturePipeline const pipeline;
  CreatureRenderRequest strike{};
  strike.archetype = ArchetypeRegistry::k_humanoid_base;
  strike.lod = CreatureLOD::Full;
  auto gait = strike;
  auto& steps = strike.upper_body_overlay;
  steps.archetype = gait.archetype;
  steps.mode = PlaybackLayerMode::LegsOverlay;
  steps.weight = 1.0F;
  for (auto action :
       {State::RpgSwordThrust, State::RpgSwordSlashLeft, State::RpgSwordOverhead}) {
    strike.state = action;
    for (auto movement : {State::Walk, State::WalkStrafeLeft, State::Run}) {
      gait.state = steps.state = movement;
      for (int i = 0; i < 48; ++i) {
        SCOPED_TRACE(::testing::Message()
                     << "strike=" << static_cast<int>(action)
                     << " gait=" << static_cast<int>(movement) << " frame=" << i);
        strike.phase = static_cast<float>(i) / 47.0F;
        gait.phase = steps.phase = static_cast<float>((i * 3) % 64) / 64.0F;
        MotionProbeSubmitter walking;
        MotionProbeSubmitter hitting;
        pipeline.submit_requests(std::span(&gait, 1), walking);
        pipeline.submit_requests(std::span(&strike, 1), hitting);
        ASSERT_EQ(walking.bones.size(), Render::Humanoid::k_bone_count);
        ASSERT_EQ(hitting.bones.size(), Render::Humanoid::k_bone_count);
        auto pos = [&](Bone bone) {
          return hitting.bones[static_cast<std::size_t>(bone)].column(3).toVector3D();
        };
        auto check = [&](Bone hip, Bone knee, Bone foot) {
          auto const ground = walking.bones[static_cast<std::size_t>(foot)].column(3);
          EXPECT_NEAR(pos(foot).y(), ground.y(), 0.025F);
          EXPECT_NEAR((pos(hip) - pos(knee)).length(), HP::UPPER_LEG_LEN, 0.002F);
          EXPECT_NEAR((pos(knee) - pos(foot)).length(), HP::LOWER_LEG_LEN, 0.002F);
        };
        check(Bone::HipL, Bone::KneeL, Bone::FootL);
        check(Bone::HipR, Bone::KneeR, Bone::FootR);

        if (i == 45) {
          // The same instant, on the other side of the change from an
          // action with stepping legs to a gait with a recovering torso.
          auto recovery = gait;
          auto& link = recovery.transition;
          link.archetype = gait.archetype;
          link.upper_body_weight = link.lower_body_weight = link.stride_weight = 1.0F;
          link.sources[0] = {.state = action,
                             .clip_id = ArchetypeRegistry::instance().resolve_bpat_clip(
                                 strike.archetype, action),
                             .phase = strike.phase,
                             .upper_body_share = 1.0F,
                             .lower_body_share = 1.0F};
          MotionProbeSubmitter recovering;
          pipeline.submit_requests(std::span(&recovery, 1), recovering);
          ASSERT_EQ(recovering.bones.size(), hitting.bones.size());
          for (auto bone : {Bone::HandL, Bone::HandR, Bone::FootL, Bone::FootR}) {
            auto const joint =
                recovering.bones[static_cast<std::size_t>(bone)].column(3);
            EXPECT_LT((joint.toVector3D() - pos(bone)).length(), 0.001F);
          }
        }
      }
    }
  }
}

TEST(HumanoidMotionQuality, TurningIntoASidestepDuringASlashKeepsBothFeetContinuous) {
  using namespace Render::Creature;
  using Bone = Render::Humanoid::HumanoidBone;
  using State = AnimationStateId;
  Pipeline::CreaturePipeline const pipeline;
  CreatureRenderRequest strike{};
  strike.archetype = ArchetypeRegistry::k_humanoid_base;
  strike.lod = CreatureLOD::Full;
  strike.state = State::RpgSwordSlashLeft;
  strike.phase = 0.42F;
  auto& steps = strike.upper_body_overlay;
  steps.archetype = strike.archetype;
  steps.mode = PlaybackLayerMode::LegsOverlay;
  steps.weight = 1.0F;
  auto clip = [&](State state) {
    return ArchetypeRegistry::instance().resolve_bpat_clip(strike.archetype, state);
  };
  for (auto side : {State::RunStrafeLeft, State::RunStrafeRight}) {
    for (int frame = 0; frame < 32; ++frame) {
      steps.phase = static_cast<float>(frame) / 32.0F;
      MotionProbeSubmitter previous;
      for (int i = 0; i <= 20; ++i) {
        SCOPED_TRACE(::testing::Message() << "frame=" << frame << " turn=" << i);
        float const mix = static_cast<float>(i) / 20.0F;
        steps.state = mix > 0.5F ? side : State::Run;
        auto const other = mix > 0.5F ? State::Run : side;
        steps.clip_id = clip(steps.state);
        steps.stride_blend = {.direction = {other, clip(other)},
                              .direction_weight = std::min(mix, 1.0F - mix)};
        MotionProbeSubmitter current;
        pipeline.submit_requests(std::span(&strike, 1), current);
        ASSERT_EQ(current.bones.size(), Render::Humanoid::k_bone_count);
        if (!previous.bones.empty()) {
          auto travel = [&](Bone bone) {
            auto const b = static_cast<std::size_t>(bone);
            return (current.bones[b].column(3) - previous.bones[b].column(3)).length();
          };
          EXPECT_LT(travel(Bone::FootL), 0.06F);
          EXPECT_LT(travel(Bone::FootR), 0.06F);
          EXPECT_LT(travel(Bone::HandR), 0.0001F);
          EXPECT_LT(travel(Bone::HandL), 0.0001F);
        }
        previous.bones = std::move(current.bones);
      }
    }
  }
}

struct MotionMeasurements {
  float max_speed{0.0F};
  float max_angular_speed{0.0F};
  int rapid_reversals{0};
  float excursion{0.0F};
};

auto measure_motion(const std::vector<QMatrix4x4>& track,
                    float dt) -> MotionMeasurements {

  constexpr float k_turn_floor = 0.01F;
  // A breath moves him by less than this from one picture to the next.
  constexpr float k_step_floor = 0.003F;
  MotionMeasurements result;
  std::vector<int> reversals;
  for (std::size_t i = 1; i < track.size(); ++i) {
    auto const position = track[i].column(3).toVector3D();
    auto const step = position - track[i - 1].column(3).toVector3D();
    result.excursion = std::max(
        result.excursion, (position - track.front().column(3).toVector3D()).length());
    result.max_speed = std::max(result.max_speed, step.length() / dt);
    for (int axis = 0; axis < 3; ++axis) {
      float const dot =
          QVector3D::dotProduct(track[i].column(axis).toVector3D().normalized(),
                                track[i - 1].column(axis).toVector3D().normalized());
      float const degrees =
          std::acos(std::clamp(dot, -1.0F, 1.0F)) * 180.0F / std::numbers::pi_v<float>;
      result.max_angular_speed = std::max(result.max_angular_speed, degrees / dt);
    }
    if (i < 2) {
      continue;
    }
    auto const previous_step =
        track[i - 1].column(3).toVector3D() - track[i - 2].column(3).toVector3D();

    bool reverses =
        step.length() > k_step_floor && previous_step.length() > k_step_floor &&
        QVector3D::dotProduct(step.normalized(), previous_step.normalized()) < -0.5F;
    for (int axis = 0; axis < 3; ++axis) {
      auto const direction = track[i].column(axis).toVector3D().normalized();
      auto const previous = track[i - 1].column(axis).toVector3D().normalized();
      auto const before = track[i - 2].column(axis).toVector3D().normalized();
      auto const turn = direction - previous;
      auto const previous_turn = previous - before;
      reverses =
          reverses ||
          (turn.length() > k_turn_floor && previous_turn.length() > k_turn_floor &&
           QVector3D::dotProduct(turn.normalized(), previous_turn.normalized()) <
               -0.5F);
    }
    if (reverses) {
      reversals.push_back(static_cast<int>(i));
    }
    std::erase_if(reversals, [&](int frame) {
      return static_cast<float>(static_cast<int>(i) - frame) * dt > 0.2F;
    });
    result.rapid_reversals =
        std::max(result.rapid_reversals, static_cast<int>(reversals.size()));
  }
  return result;
}

TEST(HumanoidMotionQuality, DetectorDistinguishesSmoothMotionFromShakeAndSnap) {
  std::vector<QMatrix4x4> smooth, shaking, spinning, rocking;
  for (int frame = 0; frame <= 60; ++frame) {
    float const t = static_cast<float>(frame) / 60.0F;
    QMatrix4x4 pose;
    pose.translate(0.1F * std::sin(t * 2.0F * std::numbers::pi_v<float>), 0, 0);
    smooth.push_back(pose);
    pose.setToIdentity();
    pose.translate(frame % 2 == 0 ? 0.02F : -0.02F, 0, 0);
    shaking.push_back(pose);
    pose.setToIdentity();
    pose.rotate(static_cast<float>(frame) * 30.0F, 0, 1, 0);
    spinning.push_back(pose);
    pose.setToIdentity();
    pose.rotate(frame % 2 == 0 ? 1.0F : -1.0F, 0, 1, 0);
    rocking.push_back(pose);
  }
  EXPECT_LT(measure_motion(smooth, 1.0F / 60.0F).rapid_reversals, 3);
  EXPECT_GE(measure_motion(shaking, 1.0F / 60.0F).rapid_reversals, 3);
  EXPECT_GE(measure_motion(rocking, 1.0F / 60.0F).rapid_reversals, 3);
  EXPECT_GT(measure_motion(spinning, 1.0F / 60.0F).max_angular_speed, 360.0F);
  smooth[30].translate(0.3F, 0, 0);
  EXPECT_GT(measure_motion(smooth, 1.0F / 60.0F).max_speed, 4.0F);
}

TEST(HumanoidMotionQuality, WholeBodyTurnKeepsItsDirectionAcrossTheCrossfade) {
  ScopedFlatTerrain const terrain(0.0F);
  Engine::Core::StandaloneEntity scratch(7347U);
  auto& entity = scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1, 12);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->render_individuals_per_unit_override = 1;
  entity.add_component<Engine::Core::TransformComponent>();
  Render::GL::DrawContext ctx{};
  ctx.entity = &entity;
  ctx.allow_template_cache = false;
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  Render::GL::HumanoidRendererBase const owner;
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(owner, ctx, {}, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  auto request = prep.bodies.requests().front();
  request.state = Render::Creature::AnimationStateId::AttackSword;
  request.clip_id = Animation::k_humanoid_rpg_sword_spin_clip;
  request.transition.archetype = request.archetype;
  request.transition.sources[0] = {
      .state = Render::Creature::AnimationStateId::RpgSwordSlashRight,
      .clip_id = Animation::k_humanoid_rpg_sword_slash_right_clip,
      .phase = 0.83F,
      .upper_body_share = 1.0F,
      .lower_body_share = 1.0F,
  };
  Render::Creature::Pipeline::CreaturePipeline const pipeline;
  QVector3D previous;
  float turned = 0.0F;
  for (int frame = 0; frame <= 11; ++frame) {
    float const t = static_cast<float>(frame) / 30.0F;
    request.phase = 0.156F + t / 0.92F;
    float const weight = Animation::humanoid_transition_link_weight(t, 0.26F);
    request.transition.upper_body_weight = weight;
    request.transition.lower_body_weight = weight;
    MotionProbeSubmitter sink;
    pipeline.submit_requests(std::span(&request, 1), sink);
    ASSERT_EQ(sink.bones.size(), Render::Humanoid::k_bone_count);
    constexpr auto pelvis =
        static_cast<std::size_t>(Render::Humanoid::HumanoidBone::Pelvis);
    auto axis = sink.bones[pelvis].column(0).toVector3D();
    axis.setY(0.0F);
    axis.normalize();
    if (frame > 0) {
      float const delta =
          qRadiansToDegrees(std::atan2(QVector3D::crossProduct(previous, axis).y(),
                                       QVector3D::dotProduct(previous, axis)));
      EXPECT_GE(delta, -3.0F) << frame;
      EXPECT_LT(delta, 80.0F) << frame;
      turned += delta;
    }
    previous = axis;
  }
  EXPECT_NEAR(turned, 360.0F, 12.0F);
}

TEST(HumanoidMotionQuality, ABlowShowsInTheTrunkAtOnceAndLeavesTheFootHeStandsOn) {
  using Bone = Render::Humanoid::HumanoidBone;
  ScopedFlatTerrain const terrain(0.0F);
  Engine::Core::StandaloneEntity scratch(881U);
  auto& entity = scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1, 12);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->render_individuals_per_unit_override = 1;
  entity.add_component<Engine::Core::TransformComponent>();
  Render::GL::DrawContext ctx{};
  ctx.entity = &entity;
  ctx.allow_template_cache = false;
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  Render::GL::HumanoidRendererBase const owner;
  Render::Creature::Pipeline::CreaturePipeline const pipeline;

  constexpr int k_struck_at = 30;
  std::vector<std::vector<QMatrix4x4>> frames;
  for (int frame = 0; frame <= k_struck_at + 40; ++frame) {
    Render::GL::AnimationInputs anim{};
    anim.time = static_cast<float>(frame) / 60.0F;
    anim.simulation_owns_root_motion = true;
    anim.is_in_melee_lock = true;
    float const since = static_cast<float>(frame - k_struck_at) / 60.0F;
    anim.is_hit_reacting = since >= 0.0F && since < 0.3F;
    anim.hit_reaction_progress = std::clamp(since / 0.3F, 0.0F, 1.0F);
    anim.hit_reaction_intensity = 1.0F;
    anim.hit_recoil_z = -0.2F;
    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(static_cast<std::uint32_t>(frame)), prep);
    ASSERT_FALSE(prep.bodies.requests().empty());
    MotionProbeSubmitter sink;
    pipeline.submit_requests(prep.bodies.requests().first(1), sink);
    ASSERT_EQ(sink.bones.size(), Render::Humanoid::k_bone_count);
    frames.push_back(sink.bones);
  }
  auto const moved = [&](int after, Bone bone) {
    auto const place = [&](int frame) {
      return frames[static_cast<std::size_t>(frame)][static_cast<std::size_t>(bone)]
          .column(3)
          .toVector3D();
    };
    return place(k_struck_at + after) - place(k_struck_at - 1);
  };

  EXPECT_LT(moved(3, Bone::Head).z(), -0.10F)
      << "a blow to a man facing it has to throw his head back at once";
  EXPECT_LT(moved(3, Bone::Head).z(), 1.5F * moved(3, Bone::Chest).z());
  // He catches himself with the right one.
  for (int after = 0; after <= 3; ++after) {
    EXPECT_LT(moved(after, Bone::FootL).length(), 0.02F) << after << " frames in";
  }
  EXPECT_LT(moved(40, Bone::Head).length(), 0.04F)
      << "and he comes back to where he stood, but for a breath";
}

TEST(HumanoidMotionQuality, MeleeHitsRecoveryAndRetargetingStayVisuallyContinuous) {
  using Bone = Render::Humanoid::HumanoidBone;
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  constexpr auto chest = static_cast<std::size_t>(Bone::Chest);
  auto const bind_local = bind[chest].inverted();
  constexpr std::array observed{Bone::FootL,
                                Bone::FootR,
                                Bone::Pelvis,
                                Bone::Chest,
                                Bone::Head,
                                Bone::HandL,
                                Bone::HandR};
  ScopedFlatTerrain const terrain(0.0F);
  for (int fps : {30, 60, 120}) {
    for (auto family : {Engine::Core::CombatAttackFamily::Sword,
                        Engine::Core::CombatAttackFamily::Spear}) {
      for (unsigned seed : {17U, 91U}) {
        SCOPED_TRACE(::testing::Message()
                     << "fps=" << fps << " family=" << static_cast<int>(family)
                     << " seed=" << seed);
        Engine::Core::StandaloneEntity scratch(seed);
        auto& entity = scratch.entity();
        auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1, 12);
        unit->spawn_type = family == Engine::Core::CombatAttackFamily::Sword
                               ? Game::Units::SpawnType::Swordsman
                               : Game::Units::SpawnType::Spearman;
        unit->render_individuals_per_unit_override = 2;
        auto* transform = entity.add_component<Engine::Core::TransformComponent>();
        transform->scale = {1.0F, 1.0F, 1.0F};
        Render::GL::DrawContext ctx{};
        ctx.entity = &entity;
        ctx.allow_template_cache = false;
        ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
        Render::GL::HumanoidRendererBase const owner;
        Render::Creature::Pipeline::CreaturePipeline const pipeline;
        std::array<std::vector<QMatrix4x4>, observed.size()> tracks;
        float const dt = 1.0F / static_cast<float>(fps);
        for (int frame = 0; frame <= 5 * fps; ++frame) {
          float const t = static_cast<float>(frame) * dt;
          Render::GL::AnimationInputs anim{};
          anim.time = t;
          anim.is_in_melee_lock = true;
          anim.is_melee = true;
          anim.attack_family = family;
          // A blow traced from its clip has the whole body and is thrown to the
          // end, so with seed 91 the attacking stops where a swing does.
          anim.is_attacking = t >= 0.5F && t < (seed == 91U ? 2.5F : 3.0F);
          if (seed == 91U) {
            anim.has_authored_action_clip = true;
            anim.has_authored_action_phase = anim.is_attacking;
            anim.authored_action_clip =
                family == Engine::Core::CombatAttackFamily::Sword
                    ? Animation::k_humanoid_attack_sword_a_clip
                    : Animation::k_humanoid_attack_spear_a_clip;
            anim.authored_action_phase = std::fmod(std::max(0.0F, t - 0.5F), 1.0F);
          }

          float const hit_start = t < 2.0F ? 1.2F : 2.2F;
          float const hit_duration = t < 2.0F ? 0.3F : 0.6F;
          anim.is_hit_reacting = t >= hit_start && t < hit_start + hit_duration;
          anim.hit_reaction_kind = t < 2.0F ? Engine::Core::HitReactionKind::Flinch
                                            : Engine::Core::HitReactionKind::Stagger;
          anim.hit_reaction_progress =
              std::clamp((t - hit_start) / hit_duration, 0.0F, 1.0F);
          anim.hit_reaction_intensity =
              anim.is_hit_reacting ? 1.0F - anim.hit_reaction_progress : 0.0F;
          anim.hit_recoil_z = -0.1F * anim.hit_reaction_intensity;
          transform->rotation.y = t < 3.5F ? 0.0F : 90.0F;
          Render::Humanoid::HumanoidPreparation prep;
          Render::Humanoid::prepare_humanoid_instances(
              owner, ctx, anim, test_runtime(static_cast<std::uint32_t>(frame)), prep);
          ASSERT_FALSE(prep.bodies.requests().empty());
          MotionProbeSubmitter sink;
          pipeline.submit_requests(prep.bodies.requests().first(1), sink);
          ASSERT_EQ(sink.bones.size(), Render::Humanoid::k_bone_count)
              << "motion checks require the actual rendered skeleton";
          // Check the final blend as well as the individual baked poses. The
          // attack and the stride can be drawn from different clips.
          auto const local = sink.bones[chest].inverted();
          for (auto const bone : {Bone::ShoulderL, Bone::ShoulderR}) {
            auto const joint = static_cast<std::size_t>(bone);
            auto const anchor = bind_local.map(bind[joint].column(3).toVector3D());
            auto const drawn = local.map(sink.bones[joint].column(3).toVector3D());
            EXPECT_LT((drawn - anchor).length(),
                      0.5F * Render::GL::HumanProportions::UPPER_ARM_R)
                << "frame=" << frame << " bone=" << Render::Humanoid::bone_name(bone);
          }
          for (std::size_t b = 0; b < observed.size(); ++b) {
            auto const& bone = sink.bones[static_cast<std::size_t>(observed[b])];
            for (int element = 0; element < 16; ++element) {
              ASSERT_TRUE(std::isfinite(bone.constData()[element]))
                  << "frame=" << frame << " bone=" << static_cast<int>(observed[b]);
            }
            tracks[b].push_back(bone);
          }
        }
        for (std::size_t b = 0; b < observed.size(); ++b) {
          SCOPED_TRACE(Render::Humanoid::bone_name(observed[b]));
          auto const motion = measure_motion(tracks[b], dt);
          bool const hand = observed[b] == Bone::HandL || observed[b] == Bone::HandR;

          EXPECT_LT(motion.max_speed, hand ? 15.0F : 4.5F);
          // Such a blow turns the chest as fast as its clip does, about 420
          // degrees a second in a one-second sword cut.
          bool const chest_in_a_traced_blow = seed == 91U && observed[b] == Bone::Chest;
          EXPECT_LT(motion.max_angular_speed,
                    hand                     ? 1440.0F
                    : chest_in_a_traced_blow ? 480.0F
                                             : 360.0F);
          EXPECT_LT(motion.rapid_reversals, 3);

          std::vector<QMatrix4x4> const combat_track(tracks[b].begin(),
                                                     tracks[b].begin() + 3 * fps);
          if (hand) {
            EXPECT_GT(measure_motion(combat_track, dt).excursion, 0.05F)
                << "a frozen attack must not pass";
          }
        }
      }
    }
  }
}

TEST(HumanoidPrepare, CombatAttackEmphasisScalesUpperBodyOverlayWeight) {
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/emphasis_overlay_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.prioritize_action_over_locomotion = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.phase = CombatVisualTransactionPhase::Anticipation;
  anim.inputs.combat_visual.phase_progress = 0.5F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Sword;

  anim.inputs.combat_visual.attack_emphasis = 0.75F;
  auto const restrained = resolve_humanoid_animation_selection(spec, anim, 29U);

  anim.inputs.combat_visual.attack_emphasis = 1.18F;
  auto const forceful = resolve_humanoid_animation_selection(spec, anim, 29U);

  ASSERT_TRUE(restrained.upper_body_overlay.active());
  ASSERT_TRUE(forceful.upper_body_overlay.active());
  EXPECT_GT(forceful.upper_body_overlay.weight,
            restrained.upper_body_overlay.weight + 0.15F);
}

TEST(HumanoidPrepare, ExitBlendSelectionCarriesFullBodyOutgoingClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CombatVisualTransactionPhase;
  using Render::Creature::PlaybackLayerMode;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/exit_blend_selection";
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.inputs.combat_visual.authoritative = true;
  anim.inputs.combat_visual.active = true;
  anim.inputs.combat_visual.is_melee = true;
  anim.inputs.combat_visual.phase = CombatVisualTransactionPhase::ExitBlend;
  anim.inputs.combat_visual.exit_blend_progress = 0.2F;
  anim.inputs.combat_visual.attack_family = Animation::CombatAttackFamily::Sword;

  auto const selection = resolve_humanoid_animation_selection(spec, anim, 31U);

  EXPECT_EQ(selection.state, AnimationStateId::AttackSword);
  EXPECT_TRUE(selection.full_body_blend.active());
  EXPECT_EQ(selection.full_body_blend.mode, PlaybackLayerMode::FullBodyBlend);
  EXPECT_NE(selection.full_body_blend.state, selection.state);
  EXPECT_GT(selection.full_body_blend.weight, 0.2F);
}

TEST(HumanoidPrepare, CreaturePipelineUpperBodyOverlayKeepsLegsOnBaseClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CreatureLOD;
  using Render::Creature::CreatureRenderRequest;
  using Render::Creature::PlaybackLayerMode;
  using Bone = Render::Humanoid::HumanoidBone;

  CreatureRenderRequest walk{};
  walk.archetype = ArchetypeRegistry::k_humanoid_base;
  walk.state = AnimationStateId::Walk;
  walk.phase = 0.23F;
  walk.lod = CreatureLOD::Full;

  auto const walk_palette = request_bone_palette_copy(walk);

  CreatureRenderRequest attack = walk;
  attack.state = AnimationStateId::AttackSword;
  attack.phase = 0.41F;
  auto const attack_palette = request_bone_palette_copy(attack);

  CreatureRenderRequest overlay = walk;
  overlay.upper_body_overlay.archetype = ArchetypeRegistry::k_humanoid_base;
  overlay.upper_body_overlay.state = AnimationStateId::AttackSword;
  overlay.upper_body_overlay.phase = 0.41F;
  overlay.upper_body_overlay.weight = 1.0F;
  overlay.upper_body_overlay.mode = PlaybackLayerMode::UpperBodyOverlay;
  auto const overlay_palette = request_bone_palette_copy(overlay);

  auto const foot_index = static_cast<std::size_t>(Bone::FootL);
  auto const hand_index = static_cast<std::size_t>(Bone::HandR);
  auto const forearm_index = static_cast<std::size_t>(Bone::ForearmR);
  auto const pelvis_index = static_cast<std::size_t>(Bone::Pelvis);
  auto const neck_index = static_cast<std::size_t>(Bone::Neck);
  CreatureRenderRequest stepping = attack;
  stepping.upper_body_overlay.archetype = walk.archetype;
  stepping.upper_body_overlay.state = walk.state;
  stepping.upper_body_overlay.phase = walk.phase;
  stepping.upper_body_overlay.weight = 1.0F;
  stepping.upper_body_overlay.mode = PlaybackLayerMode::LegsOverlay;
  auto const stepping_palette = request_bone_palette_copy(stepping);
  ASSERT_GT(stepping_palette.size(), foot_index);
  ASSERT_GT(attack_palette.size(), foot_index);
  for (auto bone : {Bone::Pelvis, Bone::Chest, Bone::HandL, Bone::HandR}) {
    auto const index = static_cast<std::size_t>(bone);
    EXPECT_LT(max_matrix_delta(stepping_palette[index], attack_palette[index]),
              1.0e-5F);
  }
  EXPECT_GT(max_matrix_delta(stepping_palette[foot_index], attack_palette[foot_index]),
            1.0e-3F);
  stepping.upper_body_overlay.phase = 0.73F;
  auto const later = request_bone_palette_copy(stepping);
  ASSERT_GT(later.size(), foot_index);
  EXPECT_GT(max_matrix_delta(stepping_palette[foot_index], later[foot_index]), 1.0e-3F);
  EXPECT_LT(max_matrix_delta(stepping_palette[hand_index], later[hand_index]), 1.0e-5F);

  ASSERT_GT(overlay_palette.size(), hand_index);
  ASSERT_GT(attack_palette.size(), hand_index);
  ASSERT_GT(walk_palette.size(), hand_index);

  EXPECT_LT(max_matrix_delta(overlay_palette[foot_index], walk_palette[foot_index]),
            1.0e-5F);
  EXPECT_GT(max_matrix_delta(overlay_palette[foot_index], attack_palette[foot_index]),
            1.0e-3F);
  EXPECT_GT(max_matrix_delta(overlay_palette[hand_index], walk_palette[hand_index]),
            1.0e-3F);

  overlay.upper_body_overlay.mode = PlaybackLayerMode::UpperBodyAndLegsOverlay;
  auto const planted_palette = request_bone_palette_copy(overlay);
  auto const lead_foot_index = static_cast<std::size_t>(Bone::FootR);
  ASSERT_GT(planted_palette.size(), lead_foot_index);
  ASSERT_GT(walk_palette.size(), lead_foot_index);
  EXPECT_LT(max_matrix_delta(planted_palette[pelvis_index], walk_palette[pelvis_index]),
            1.0e-5F);
  EXPECT_LT(max_matrix_delta(planted_palette[hand_index], overlay_palette[hand_index]),
            1.0e-5F);
  auto const& planted_foot = planted_palette[lead_foot_index];
  EXPECT_GT(max_matrix_delta(planted_foot, walk_palette[lead_foot_index]), 1.0e-3F);

  auto const bind = Render::Humanoid::humanoid_bind_palette();
  auto posed_global = [&](const auto& palette, std::size_t bone) {
    return palette[bone] * bind[bone];
  };
  QMatrix4x4 const overlay_hand_local =
      posed_global(overlay_palette, forearm_index).inverted() *
      posed_global(overlay_palette, hand_index);
  QMatrix4x4 const attack_hand_local =
      posed_global(attack_palette, forearm_index).inverted() *
      posed_global(attack_palette, hand_index);
  EXPECT_LT(max_matrix_delta(overlay_hand_local, attack_hand_local), 1.0e-4F);

  QVector3D const pelvis =
      posed_global(overlay_palette, pelvis_index).column(3).toVector3D();
  QVector3D const neck =
      posed_global(overlay_palette, neck_index).column(3).toVector3D();
  ASSERT_GT((neck - pelvis).lengthSquared(), 1.0e-6F);
  EXPECT_GT((neck - pelvis).normalized().y(), 0.72F);
}

TEST(HumanoidPrepare, CreaturePipelineSpearOverlayKeepsArmChainAnatomical) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CreatureLOD;
  using Render::Creature::CreatureRenderRequest;
  using Render::Creature::PlaybackLayerMode;
  using Bone = Render::Humanoid::HumanoidBone;

  CreatureRenderRequest request{};
  request.archetype = ArchetypeRegistry::k_humanoid_base;
  request.state = AnimationStateId::Idle;
  request.phase = 0.30F;
  request.lod = CreatureLOD::Full;
  request.upper_body_overlay.archetype = ArchetypeRegistry::k_humanoid_base;
  request.upper_body_overlay.state = AnimationStateId::AttackSpear;
  request.upper_body_overlay.phase = 0.61F;
  request.upper_body_overlay.mode = PlaybackLayerMode::UpperBodyOverlay;

  auto const bind = Render::Humanoid::humanoid_bind_palette();
  auto const shoulder_l = static_cast<std::size_t>(Bone::ShoulderL);
  auto const hand_l = static_cast<std::size_t>(Bone::HandL);
  auto const shoulder_r = static_cast<std::size_t>(Bone::ShoulderR);
  auto const hand_r = static_cast<std::size_t>(Bone::HandR);
  auto max_arm_reach = [&](const auto& palette) {
    auto position = [&](std::size_t bone) {
      return (palette[bone] * bind[bone]).column(3).toVector3D();
    };
    return std::max((position(hand_l) - position(shoulder_l)).length(),
                    (position(hand_r) - position(shoulder_r)).length());
  };

  CreatureRenderRequest attack = request;
  attack.state = AnimationStateId::AttackSpear;
  attack.phase = 0.61F;
  attack.upper_body_overlay = {};
  auto const attack_palette = request_bone_palette_copy(attack);
  ASSERT_GT(attack_palette.size(), hand_r);
  EXPECT_LE(max_arm_reach(attack_palette), 0.60F);

  for (float const weight : {0.25F, 0.50F, 0.75F, 1.0F}) {
    request.upper_body_overlay.weight = weight;
    auto const palette = request_bone_palette_copy(request);
    ASSERT_GT(palette.size(), hand_r);
    EXPECT_LE(max_arm_reach(palette), 0.60F) << "overlay weight=" << weight;
  }
}

TEST(HumanoidPrepare, MountedSpearFrameInterpolationKeepsArmChainAnatomical) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CreatureLOD;
  using Render::Creature::CreatureRenderRequest;
  using Bone = Render::Humanoid::HumanoidBone;

  CreatureRenderRequest request{};
  request.archetype = ArchetypeRegistry::k_rider_base;
  request.state = AnimationStateId::RidingCharge;
  request.lod = CreatureLOD::Full;

  auto const bind = Render::Humanoid::humanoid_bind_palette();
  auto const shoulder_l = static_cast<std::size_t>(Bone::ShoulderL);
  auto const hand_l = static_cast<std::size_t>(Bone::HandL);
  auto const shoulder_r = static_cast<std::size_t>(Bone::ShoulderR);
  auto const hand_r = static_cast<std::size_t>(Bone::HandR);
  auto max_arm_reach = [&](const auto& palette) {
    auto position = [&](std::size_t bone) {
      return (palette[bone] * bind[bone]).column(3).toVector3D();
    };
    return std::max((position(hand_l) - position(shoulder_l)).length(),
                    (position(hand_r) - position(shoulder_r)).length());
  };

  for (auto const clip : {Animation::k_humanoid_riding_spear_thrust_clip,
                          Animation::k_humanoid_riding_charge_clip}) {
    request.clip_id = clip;
    for (int frame = 0; frame <= 100; ++frame) {
      request.phase = static_cast<float>(frame) / 100.0F;
      auto const palette = request_bone_palette_copy(request);
      ASSERT_GT(palette.size(), hand_r);
      EXPECT_LE(max_arm_reach(palette), 0.60F)
          << "clip=" << clip << " phase=" << request.phase;
    }
  }

  request.clip_id = Animation::k_humanoid_riding_spear_thrust_clip;
  request.full_body_blend.archetype = ArchetypeRegistry::k_rider_base;
  request.full_body_blend.state = AnimationStateId::RidingCharge;
  request.full_body_blend.clip_id = Animation::k_humanoid_riding_charge_clip;
  request.full_body_blend.mode = Render::Creature::PlaybackLayerMode::FullBodyBlend;
  for (float const action_phase : {0.25F, 0.50F, 0.75F}) {
    request.phase = action_phase;
    for (float const base_phase : {0.0F, 0.25F, 0.50F, 0.75F}) {
      request.full_body_blend.phase = base_phase;
      for (float const weight : {0.25F, 0.50F, 0.75F}) {
        request.full_body_blend.weight = weight;
        auto const palette = request_bone_palette_copy(request);
        ASSERT_GT(palette.size(), hand_r);
        EXPECT_LE(max_arm_reach(palette), 0.60F)
            << "action_phase=" << action_phase << " base_phase=" << base_phase
            << " weight=" << weight;
      }
    }
  }
}

TEST(HumanoidPrepare, CreaturePipelineReportsBlendRequestStats) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::CreatureLOD;
  using Render::Creature::CreatureRenderRequest;
  using Render::Creature::PlaybackLayerMode;

  CreatureRenderRequest request{};
  request.archetype = ArchetypeRegistry::k_humanoid_base;
  request.state = AnimationStateId::AttackSword;
  request.phase = 0.35F;
  request.lod = CreatureLOD::Full;
  request.full_body_blend.archetype = ArchetypeRegistry::k_humanoid_base;
  request.full_body_blend.state = AnimationStateId::Walk;
  request.full_body_blend.phase = 0.2F;
  request.full_body_blend.weight = 0.4F;
  request.full_body_blend.mode = PlaybackLayerMode::FullBodyBlend;
  request.upper_body_overlay.archetype = ArchetypeRegistry::k_humanoid_base;
  request.upper_body_overlay.state = AnimationStateId::AttackSword;
  request.upper_body_overlay.phase = 0.35F;
  request.upper_body_overlay.weight = 0.75F;
  request.upper_body_overlay.mode = PlaybackLayerMode::UpperBodyOverlay;

  auto const stats = submit_request_stats(request);

  EXPECT_EQ(stats.entities_submitted, 1U);
  EXPECT_EQ(stats.full_body_blend_requests, 1U);
  EXPECT_EQ(stats.upper_body_overlay_requests, 1U);
}

TEST(HumanoidPrepare, ConstructionVariantTableMapsFourRolesToExpectedRequests) {
  class FixedSpecRenderer final : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::Pipeline::UnitVisualSpec spec)
        : Render::GL::HumanoidRendererBase(std::move(spec)) {}
  };

  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeVariantTable;

  EXPECT_GT(render_builder_submission_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic, true),
            0);

  auto const archetype_id = find_archetype_id("troops/roman/builder");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  static const ArchetypeVariantTable k_variant_table = [archetype_id]() {
    ArchetypeVariantTable t{};
    t.variant_trigger_pose = Render::Creature::PoseIntent::Construct;
    t.variant_stride = 4;
    t.variant_is_seed_based = true;
    t.archetype_for_variant[0] = archetype_id;
    t.state_for_variant[0] = AnimationStateId::AttackSword;
    t.archetype_for_variant[1] = archetype_id;
    t.state_for_variant[1] = AnimationStateId::AttackSword;
    t.archetype_for_variant[2] = archetype_id;
    t.state_for_variant[2] = AnimationStateId::AttackSword;
    t.archetype_for_variant[3] = archetype_id;
    t.state_for_variant[3] = AnimationStateId::Hold;
    return t;
  }();

  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/construction_variant_role_renderer";
  spec.archetype_id = archetype_id;
  spec.animation_manifest.variant_table = &k_variant_table;
  FixedSpecRenderer const owner(spec);

  Engine::Core::StandaloneEntity entity_scratch(17);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  auto* builder = entity.add_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(builder, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->render_individuals_per_unit_override = 16;
  builder->in_progress = true;
  builder->has_construction_site = true;
  builder->at_construction_site = true;
  builder->build_time = 10.0F;
  builder->time_remaining = 6.0F;
  builder->construction_site_x = 2.0F;
  builder->construction_site_z = 0.0F;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;
  ctx.animation_time = 0.25F;
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.time = ctx.animation_time;
  anim.is_constructing = true;
  anim.construction_progress = 0.40F;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  ASSERT_EQ(prep.bodies.requests().size(), 16U);

  for (auto const& req : prep.bodies.requests()) {
    auto const role = Animation::resolve_humanoid_construction_role({
        .seed = req.seed,
        .variant_table_can_select_roles = true,
        .variant_stride = k_variant_table.variant_stride,
        .variant_is_seed_based = k_variant_table.variant_is_seed_based,
    });
    ASSERT_NE(role, Animation::HumanoidConstructionRole::None);

    EXPECT_EQ(req.clip_id, Animation::humanoid_construction_clip_for_role(role))
        << "a constructing soldier plays the dedicated work clip for its role, never a "
           "sword swing";
    EXPECT_EQ(req.clip_variant, 0U);
    EXPECT_GE(req.phase, 0.0F);
    EXPECT_LT(req.phase, 1.0F) << "the work clip loops on the jittered work cycle";
    if (role == Animation::HumanoidConstructionRole::KneelingChisel) {
      EXPECT_EQ(req.state, AnimationStateId::Hold);
    } else {
      EXPECT_EQ(req.state, AnimationStateId::AttackSword);
    }
  }
}

TEST(HumanoidPrepare, TheWorkJobPicksTheToolAndTheClip) {
  EXPECT_EQ(
      Animation::humanoid_construction_role_for_job(Animation::HumanoidWorkJob::Reap),
      Animation::HumanoidConstructionRole::Reap);
  EXPECT_EQ(
      Animation::humanoid_construction_role_for_job(Animation::HumanoidWorkJob::Chop),
      Animation::HumanoidConstructionRole::Hammer);
  EXPECT_EQ(
      Animation::humanoid_construction_role_for_job(Animation::HumanoidWorkJob::Quarry),
      Animation::HumanoidConstructionRole::KneelingChisel);
  EXPECT_EQ(Animation::humanoid_construction_role_for_job(
                Animation::HumanoidWorkJob::Butcher),
            Animation::HumanoidConstructionRole::Hammer)
      << "a sheep is bonked with the mallet, never knifed";
  EXPECT_EQ(
      Animation::humanoid_construction_role_for_job(Animation::HumanoidWorkJob::Build),
      Animation::HumanoidConstructionRole::None)
      << "building keeps the seeded mix of hammer, saw and chisel crews";

  EXPECT_EQ(Animation::resolve_humanoid_construction_role({
                .seed = 7U,
                .variant_table_can_select_roles = true,
                .variant_stride = 5U,
                .variant_is_seed_based = true,
                .job = Animation::HumanoidWorkJob::Reap,
            }),
            Animation::HumanoidConstructionRole::Reap);
  EXPECT_EQ(Animation::humanoid_construction_variant_for_role(
                Animation::HumanoidConstructionRole::Reap),
            4U);
  EXPECT_EQ(Animation::humanoid_construction_clip_for_role(
                Animation::HumanoidConstructionRole::Reap),
            Animation::k_humanoid_construct_reap_clip);
  EXPECT_LT(Animation::k_humanoid_construct_reap_clip,
            Animation::k_humanoid_clip_count);
}

TEST(HumanoidPrepare, BuiltInBuildersUseDifferentPoseWhileConstructing) {
  auto const* roman_idle = render_builder_bone_palette(
      "troops/roman/builder", Game::Systems::NationID::RomanRepublic, false, 10.0F);
  auto const* roman_constructing = render_builder_bone_palette(
      "troops/roman/builder", Game::Systems::NationID::RomanRepublic, true, 9.0F);
  auto const* carthage_idle = render_builder_bone_palette(
      "troops/carthage/builder", Game::Systems::NationID::Carthage, false, 10.0F);
  auto const* carthage_constructing = render_builder_bone_palette(
      "troops/carthage/builder", Game::Systems::NationID::Carthage, true, 9.0F);

  EXPECT_NE(roman_idle, roman_constructing);
  EXPECT_NE(carthage_idle, carthage_constructing);
}

auto render_builder_rigged_meshes(
    const char* renderer_id,
    Game::Systems::NationID nation_id,
    bool attacking,
    Game::Units::SpawnType spawn_type = Game::Units::SpawnType::Builder)
    -> std::vector<const Render::GL::RiggedMesh*> {
  Render::GL::reset_humanoid_runtime_context();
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
  ctx.animation_time = 0.5F;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return {};
  }
  unit->spawn_type = spawn_type;
  unit->nation_id = nation_id;
  Render::GL::AnimationInputs anim{};
  anim.time = ctx.animation_time;
  if (attacking) {
    anim.is_attacking = true;
    anim.is_melee = true;
    anim.combat_phase = Render::GL::CombatAnimPhase::Strike;
    anim.combat_phase_progress = 0.5F;
    anim.attack_family = Engine::Core::CombatAttackFamily::None;
  }
  ctx.animation_override = &anim;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  return sink.rigged_meshes;
}

TEST(HumanoidPrepare, BuiltInBuildersBrawlBareHanded) {
  for (auto const& [renderer_id, nation] :
       {std::pair{"troops/roman/builder", Game::Systems::NationID::RomanRepublic},
        std::pair{"troops/carthage/builder", Game::Systems::NationID::Carthage}}) {
    auto const idle = render_builder_rigged_meshes(renderer_id, nation, false);
    auto const fighting = render_builder_rigged_meshes(renderer_id, nation, true);
    ASSERT_FALSE(idle.empty()) << renderer_id;
    ASSERT_FALSE(fighting.empty()) << renderer_id;
    ASSERT_NE(idle.front(), nullptr) << renderer_id;
    ASSERT_NE(fighting.front(), nullptr) << renderer_id;
    EXPECT_EQ(idle.front()->vertex_count(), fighting.front()->vertex_count())
        << renderer_id
        << ": a builder in a brawl fights with bare fists, not a tool archetype";
    EXPECT_EQ(idle.front()->index_count(), fighting.front()->index_count())
        << renderer_id
        << ": a builder in a brawl fights with bare fists, not a tool archetype";
  }
}

TEST(HumanoidPrepare, BuiltInCiviliansFightWithTheCudgelInHand) {
  for (auto const& [renderer_id, nation] :
       {std::pair{"troops/roman/civilian", Game::Systems::NationID::RomanRepublic},
        std::pair{"troops/carthage/civilian", Game::Systems::NationID::Carthage}}) {
    auto const idle = render_builder_rigged_meshes(
        renderer_id, nation, false, Game::Units::SpawnType::Civilian);
    auto const fighting = render_builder_rigged_meshes(
        renderer_id, nation, true, Game::Units::SpawnType::Civilian);
    ASSERT_FALSE(idle.empty()) << renderer_id;
    ASSERT_FALSE(fighting.empty()) << renderer_id;
    EXPECT_NE(idle.front(), fighting.front())
        << renderer_id
        << ": a cornered civilian swings the cudgel archetype, not bare fists";
  }
}

TEST(HumanoidPrepare, BuiltInBuildersUseMixedConstructionToolSets) {
  EXPECT_GT(render_builder_unique_tool_mesh_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic),
            1U);
  EXPECT_GT(render_builder_unique_tool_mesh_count("troops/carthage/builder",
                                                  Game::Systems::NationID::Carthage),
            1U);
}

TEST(HumanoidPrepare, BuiltInArchersUseDedicatedBowHoldClip) {
  using Render::Creature::AnimationStateId;
  auto& registry = Render::Creature::ArchetypeRegistry::instance();

  auto const roman_id = find_archetype_id("troops/roman/archer");
  ASSERT_NE(roman_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(registry.bpat_clip(roman_id, AnimationStateId::Hold),
            Render::Creature::k_humanoid_hold_bow_clip);
  EXPECT_NE(registry.bpat_clip(roman_id, AnimationStateId::Hold),
            registry.bpat_clip(roman_id, AnimationStateId::AttackBow));

  auto const carthage_id = find_archetype_id("troops/carthage/archer");
  ASSERT_NE(carthage_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(registry.bpat_clip(carthage_id, AnimationStateId::Hold),
            Render::Creature::k_humanoid_hold_bow_clip);
  EXPECT_NE(registry.bpat_clip(carthage_id, AnimationStateId::Hold),
            registry.bpat_clip(carthage_id, AnimationStateId::AttackBow));
}

TEST(HumanoidPrepare, RoleSpecificClipsSeparateArcherMeleeAndHeldAttacks) {
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;
  spec.animation_manifest.melee_clip_override = Animation::k_humanoid_archer_melee_clip;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  auto melee = resolve_humanoid_animation_selection(spec, anim, 7U);
  ASSERT_TRUE(melee.clip_id.has_value());
  EXPECT_EQ(*melee.clip_id, Animation::k_humanoid_archer_melee_clip);

  spec.animation_manifest.melee_clip_override = Animation::k_unmapped_clip;
  anim.inputs.is_in_hold_mode = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  auto held_spear = resolve_humanoid_animation_selection(spec, anim, 7U);
  ASSERT_TRUE(held_spear.clip_id.has_value());
  EXPECT_EQ(*held_spear.clip_id, Animation::k_humanoid_hold_spear_attack_clip);

  anim.inputs.is_melee = false;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Bow;
  auto held_bow = resolve_humanoid_animation_selection(spec, anim, 7U);
  ASSERT_TRUE(held_bow.clip_id.has_value());
  EXPECT_EQ(*held_bow.clip_id, Animation::k_humanoid_hold_bow_attack_clip);
}

TEST(HumanoidPrepare, ArcherMeleeCyclesBowStrikesInsteadOfFists) {
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;
  spec.animation_manifest.melee_clip_for_variant =
      &Animation::humanoid_archer_melee_clip;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;

  std::array<std::uint16_t, 4> const expected{
      Animation::k_humanoid_archer_melee_clip,
      Animation::k_humanoid_archer_melee_sweep_clip,
      Animation::k_humanoid_archer_melee_chop_clip,
      Animation::k_humanoid_archer_melee_clip};
  for (std::uint8_t variant = 0U; variant < expected.size(); ++variant) {
    anim.inputs.attack_variant = variant;
    auto const selection = resolve_humanoid_animation_selection(spec, anim, 7U);
    ASSERT_TRUE(selection.clip_id.has_value()) << int(variant);
    EXPECT_EQ(*selection.clip_id, expected[variant]) << int(variant);
    EXPECT_TRUE(*selection.clip_id < Animation::k_humanoid_unarmed_jab_clip ||
                *selection.clip_id >= Animation::k_humanoid_unarmed_jab_clip +
                                          Animation::k_humanoid_unarmed_variant_count)
        << "archers fight with the bow, not bare fists";
  }
}

TEST(AnimationCorePlaybackManifest, UnarmedStrikesFollowTheAttackTimeline) {
  for (float const attack_phase : {0.10F, 0.48F, 0.90F}) {
    EXPECT_FLOAT_EQ(Animation::resolve_humanoid_playback_phase({
                        .state = Animation::StateId::AttackMelee,
                        .is_attacking = true,
                        .is_melee = true,
                        .attack_phase = attack_phase,
                        .gait_cycle_phase = 0.33F,
                    }),
                    attack_phase)
        << "a builder's punch must land on its own swing, not on the gait cycle";
  }
}

TEST(HumanoidPrepare, BuiltInArchersAndHealersPickTheirOwnMeleeFamily) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const spec_of =
      [&](const char* id) -> const Render::Creature::Pipeline::UnitVisualSpec* {
    auto const* humanoid = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
        registry.get_preparer(registry.get_handle(id)));
    return humanoid != nullptr ? &humanoid->visual_spec() : nullptr;
  };

  for (auto const* id : {"troops/roman/archer",
                         "troops/carthage/archer",
                         "troops/roman/commanders/marcellus"}) {
    auto const* spec = spec_of(id);
    ASSERT_NE(spec, nullptr) << id;
    EXPECT_EQ(spec->animation_manifest.melee_clip_for_variant,
              &Animation::humanoid_archer_melee_clip)
        << id;
  }
  for (auto const* id : {"troops/roman/healer", "troops/carthage/healer"}) {
    auto const* spec = spec_of(id);
    ASSERT_NE(spec, nullptr) << id;
    EXPECT_EQ(spec->animation_manifest.melee_clip_for_variant,
              &Animation::humanoid_unarmed_melee_clip)
        << id;
  }
  EXPECT_EQ(Animation::humanoid_unarmed_melee_clip(0U),
            Animation::k_humanoid_unarmed_jab_clip);
  EXPECT_EQ(Animation::humanoid_unarmed_melee_clip(1U),
            Animation::k_humanoid_unarmed_cross_clip);
  EXPECT_EQ(Animation::humanoid_unarmed_melee_clip(2U),
            Animation::k_humanoid_unarmed_hook_clip);
}

TEST(HumanoidPrepare, ArcherCommanderDrawsSidearmBladeInMeleeAndKeepsBowForRanged) {
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const* commander = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
      registry.get_preparer(registry.get_handle("troops/roman/commanders/marcellus")));
  ASSERT_NE(commander, nullptr);
  auto const loadout = Render::GL::Nation::resolve_equipment_loadout(
      "troops/roman/commanders/marcellus");
  EXPECT_NE(loadout.bow_handle, Render::GL::k_invalid_equipment_handle);
  EXPECT_NE(loadout.sword_handle, Render::GL::k_invalid_equipment_handle)
      << "Marcellus carries both his bow and a sidearm blade for close quarters";
  ASSERT_NE(commander->secondary_visual_spec(), nullptr);

  Render::GL::DrawContext ctx{};
  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.inputs.has_sword_attack_animation = true;
  anim.inputs.has_authored_action_phase = true;
  anim.inputs.authored_action_phase = 0.4F;
  anim.attack_phase = 0.9F;

  auto const& blade = commander->visual_spec_for_context(ctx, anim.inputs);
  EXPECT_EQ(blade.animation_manifest.melee_clip_for_variant, nullptr);

  std::set<std::uint16_t> strikes;
  for (auto const step : {Animation::SwordAttackAnimation::RpgSlashLeft,
                          Animation::SwordAttackAnimation::RpgSlashRight,
                          Animation::SwordAttackAnimation::RpgThrust}) {
    anim.inputs.sword_attack_animation = step;
    auto const selection = resolve_humanoid_animation_selection(blade, anim, 5U);
    ASSERT_TRUE(selection.clip_id.has_value());
    EXPECT_TRUE(*selection.clip_id == Animation::k_humanoid_rpg_sword_slash_left_clip ||
                *selection.clip_id ==
                    Animation::k_humanoid_rpg_sword_slash_right_clip ||
                *selection.clip_id == Animation::k_humanoid_rpg_sword_thrust_clip)
        << "combo step " << int(step) << " must swing the drawn sidearm sword";
    EXPECT_FLOAT_EQ(selection.phase, 0.4F)
        << "the commander's own action timeline drives the blade strike";
    strikes.insert(*selection.clip_id);
  }
  EXPECT_EQ(strikes.size(), 3U)
      << "slash left, slash right and thrust read as distinct sword strikes";
}

TEST(HumanoidPrepare, AClimbingCommanderSlingsWhatHeHeldAcrossHisBack) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const* commander = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
      registry.get_preparer(registry.get_handle("troops/roman/commanders/marcellus")));
  ASSERT_NE(commander, nullptr);

  using Render::Creature::AttachmentGrip;
  using Render::Humanoid::HumanoidBone;
  auto const count = [](const auto& spec, auto&& wanted) {
    auto const* body =
        Render::Creature::ArchetypeRegistry::instance().get(spec.archetype_id);
    return std::ranges::count_if(body->attachments_view(), wanted);
  };
  auto const held_in_hand = [&](const auto& spec) {
    return count(spec, [](const auto& piece) {
      auto const bone = static_cast<HumanoidBone>(piece.socket_bone_index);
      return bone == HumanoidBone::HandL || bone == HumanoidBone::HandR;
    });
  };
  auto const gripped = [&](const auto& spec) {
    return count(spec,
                 [](const auto& piece) { return piece.grip != AttachmentGrip::None; });
  };

  Render::GL::DrawContext const ctx{};
  Render::GL::AnimationInputs anim{};
  auto const& armed = commander->visual_spec_for_context(ctx, anim);
  ASSERT_GT(held_in_hand(armed), 0);

  anim.weapons_slung = true;
  auto const& climbing = commander->visual_spec_for_context(ctx, anim);
  EXPECT_EQ(held_in_hand(climbing), 0);
  EXPECT_EQ(gripped(climbing), gripped(armed)) << "slung, not dropped";

  EXPECT_EQ(&commander->visual_spec_for_context(ctx, anim), &climbing);

  anim.weapons_slung = false;
  EXPECT_EQ(&commander->visual_spec_for_context(ctx, anim), &armed);
}

TEST(HumanoidPrepare, ABowCommanderKeepsHisBowInHandWhenHeBlocks) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const* commander = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
      registry.get_preparer(registry.get_handle("troops/roman/commanders/marcellus")));
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(commander->secondary_visual_spec(), nullptr);

  Engine::Core::World live;
  auto* marcellus = live.create_entity();
  marcellus->add_component<Engine::Core::TransformComponent>();
  marcellus->add_component<Engine::Core::UnitComponent>()->owner_id = 1;
  auto* aim = marcellus->add_component<Engine::Core::RpgCommanderAimComponent>();
  aim->stance = Engine::Core::FpvWeaponStance::Bow;
  aim->stance_resolved = true;

  // The renderer draws from the snapshot, never the live world.
  Engine::Core::World snapshot;
  auto* drawn = snapshot.create_entity();
  (void)Engine::Core::copy_render_components(*marcellus, *drawn);

  Render::GL::DrawContext ctx{};
  ctx.entity = drawn;
  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_guarding = true;
  EXPECT_NE(&commander->visual_spec_for_context(ctx, anim.inputs),
            commander->secondary_visual_spec())
      << "blocking with the bow selected drew the sword";

  aim->stance = Engine::Core::FpvWeaponStance::Melee;
  (void)Engine::Core::copy_render_components(*marcellus, *drawn);
  EXPECT_EQ(&commander->visual_spec_for_context(ctx, anim.inputs),
            commander->secondary_visual_spec())
      << "with the blade selected he blocks with the blade";
}

namespace {

enum class HeldWeapon : std::uint8_t {
  None,
  Sword,
  Spear,
  Bow
};

auto held_weapon_name(HeldWeapon weapon) -> const char* {
  switch (weapon) {
  case HeldWeapon::Sword:
    return "sword";
  case HeldWeapon::Spear:
    return "spear";
  case HeldWeapon::Bow:
    return "bow";
  case HeldWeapon::None:
    break;
  }
  return "nothing";
}

auto weapon_in_hand_for_context(std::string_view renderer_id,
                                const Render::GL::HumanoidRendererBase& preparer,
                                Engine::Core::Entity& entity) -> HeldWeapon {
  auto const loadout = Render::GL::Nation::resolve_equipment_loadout(renderer_id);
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.entity = &entity;
  auto const anim = Render::GL::sample_anim_state(ctx);
  auto const& active_spec = preparer.visual_spec_for_context(ctx, anim);
  if (preparer.secondary_visual_spec() != nullptr &&
      &active_spec == preparer.secondary_visual_spec()) {
    return loadout.sword_handle != Render::GL::k_invalid_equipment_handle
               ? HeldWeapon::Sword
               : HeldWeapon::None;
  }
  if (loadout.bow_handle != Render::GL::k_invalid_equipment_handle) {
    return HeldWeapon::Bow;
  }
  if (loadout.spear_handle != Render::GL::k_invalid_equipment_handle) {
    return HeldWeapon::Spear;
  }
  if (loadout.sword_handle != Render::GL::k_invalid_equipment_handle) {
    return HeldWeapon::Sword;
  }
  return HeldWeapon::None;
}

auto weapon_a_clip_swings(std::uint16_t clip) -> HeldWeapon {
  switch (clip) {
  case Animation::k_humanoid_attack_sword_a_clip:
  case Animation::k_humanoid_attack_sword_b_clip:
  case Animation::k_humanoid_attack_sword_c_clip:
  case Animation::k_humanoid_rpg_sword_spin_clip:
  case Animation::k_humanoid_rpg_sword_slash_left_clip:
  case Animation::k_humanoid_rpg_sword_slash_right_clip:
  case Animation::k_humanoid_rpg_sword_overhead_clip:
  case Animation::k_humanoid_rpg_sword_thrust_clip:
  case Animation::k_humanoid_rpg_sword_finisher_clip:
    return HeldWeapon::Sword;
  case Animation::k_humanoid_attack_spear_a_clip:
  case Animation::k_humanoid_attack_spear_b_clip:
  case Animation::k_humanoid_attack_spear_c_clip:
  case Animation::k_humanoid_hold_spear_attack_clip:
  case Animation::k_humanoid_rpg_spear_step_clip:
  case Animation::k_humanoid_rpg_spear_thrust_clip:
  case Animation::k_humanoid_rpg_spear_sweep_clip:
  case Animation::k_humanoid_rpg_spear_launcher_clip:
  case Animation::k_humanoid_rpg_spear_finisher_clip:
    return HeldWeapon::Spear;
  case Animation::k_humanoid_rpg_bow_power_clip:
  case Animation::k_humanoid_attack_bow_clip:
  case Animation::k_humanoid_hold_bow_attack_clip:
  case Animation::k_humanoid_archer_melee_clip:
  case Animation::k_humanoid_archer_melee_sweep_clip:
  case Animation::k_humanoid_archer_melee_chop_clip:
    return HeldWeapon::Bow;
  default:
    break;
  }
  return HeldWeapon::None;
}

auto signature_action(Game::Units::CommanderSignatureMove move)
    -> Game::Systems::CombatActions::CombatActionId {
  using Game::Systems::CombatActions::CombatActionId;
  switch (move) {
  case Game::Units::CommanderSignatureMove::BracingThrust:
  case Game::Units::CommanderSignatureMove::PhalanxSweep:
    return CombatActionId::RtsCommanderThrust;
  case Game::Units::CommanderSignatureMove::ConsularRiposte:
  case Game::Units::CommanderSignatureMove::EncirclingCut:
    return CombatActionId::RtsCommanderCut;
  case Game::Units::CommanderSignatureMove::PointBlankVolley:
  case Game::Units::CommanderSignatureMove::HuntingShot:
    return CombatActionId::RtsCommanderShot;
  case Game::Units::CommanderSignatureMove::None:
    break;
  }
  return CombatActionId::None;
}

auto every_action_a_commander_can_pick(
    Game::Systems::CombatActions::WeaponFamily weapon)
    -> std::set<Game::Systems::CombatActions::CombatActionId> {
  using Game::Systems::CombatActions::CombatActionId;
  std::vector<CombatActionId> from{CombatActionId::None};
  for (auto const& definition :
       Game::Systems::CombatActions::all_combat_action_definitions()) {
    from.push_back(definition.id);
  }
  std::set<CombatActionId> picked;
  for (auto const current : from) {
    for (auto const intent : {Engine::Core::CommanderCombatIntentType::Light,
                              Engine::Core::CommanderCombatIntentType::Heavy,
                              Engine::Core::CommanderCombatIntentType::Jump,
                              Engine::Core::CommanderCombatIntentType::Dodge,
                              Engine::Core::CommanderCombatIntentType::Guard,
                              Engine::Core::CommanderCombatIntentType::Special,
                              Engine::Core::CommanderCombatIntentType::WeaponSwitch}) {
      for (bool const airborne : {false, true}) {
        for (bool const beyond_reach : {false, true}) {
          auto const id = Game::Systems::CombatActions::resolve_commander_action(
              current, intent, weapon, airborne, beyond_reach);
          if (id != CombatActionId::None) {
            picked.insert(id);
          }
        }
      }
    }
  }
  return picked;
}

auto clip_a_commander_swings(const Render::GL::HumanoidRendererBase& preparer,
                             Engine::Core::Entity& entity) -> std::uint16_t {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;
  ctx.animation_time = 10.0F;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(anim.is_attacking);
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      preparer, ctx, anim, test_runtime(0U), prep);
  auto const& requests = prep.bodies.requests();
  if (requests.empty()) {
    ADD_FAILURE() << "the commander produced no body request";
    return Animation::k_unmapped_clip;
  }

  auto const clip_of = [](const auto& layer) {
    return layer.clip_id != Animation::k_unmapped_clip
               ? layer.clip_id
               : Render::Creature::ArchetypeRegistry::instance().resolve_bpat_clip(
                     layer.archetype, layer.state, layer.clip_variant);
  };
  auto const& request = requests.front();
  return request.upper_body_overlay.active() ? clip_of(request.upper_body_overlay)
                                             : clip_of(request);
}

} // namespace

TEST(HumanoidPrepare, EveryCommanderFightsWithTheWeaponHeCarries) {
  using Game::Systems::CombatActions::CombatActionId;

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);

  std::vector<const Game::Units::CommanderDefinition*> roster;
  for (auto const& definition : Game::Units::all_commander_definitions()) {
    roster.push_back(&definition);
  }
  for (auto const& definition : Game::Units::historical_commander_definitions()) {
    roster.push_back(&definition);
  }

  std::set<std::string> commanders_checked;
  for (auto const* listed : roster) {
    auto const& definition = *listed;
    std::string renderer_id = definition.renderer_id;
    if (renderer_id.empty()) {
      auto const* troop_class =
          Game::Units::TroopCatalog::instance().get_class(definition.troop_type);
      ASSERT_NE(troop_class, nullptr);
      renderer_id = troop_class->visuals.renderer_id;
    }
    SCOPED_TRACE(renderer_id);
    auto const loadout = Render::GL::Nation::resolve_equipment_loadout(renderer_id);
    bool const has_any_weapon =
        loadout.sword_handle != Render::GL::k_invalid_equipment_handle ||
        loadout.spear_handle != Render::GL::k_invalid_equipment_handle ||
        loadout.bow_handle != Render::GL::k_invalid_equipment_handle;
    ASSERT_TRUE(has_any_weapon) << "a commander's model carries at least one weapon";
    auto const* preparer = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
        registry.get_preparer(registry.get_handle(renderer_id)));
    ASSERT_NE(preparer, nullptr);

    for (auto const nation :
         {Game::Systems::NationID::RomanRepublic, Game::Systems::NationID::Carthage}) {
      auto const troop =
          Game::Units::historical_commander_troop_for_nation(definition, nation);
      auto const spawn = Game::Units::spawn_typeFromTroopType(troop);
      auto const melee_family = Engine::Core::resolve_combat_attack_family(
          spawn, Engine::Core::AttackComponent::CombatMode::Melee);
      auto const weapon = melee_family == Engine::Core::CombatAttackFamily::Spear
                              ? Game::Systems::CombatActions::WeaponFamily::Spear
                              : Game::Systems::CombatActions::WeaponFamily::Sword;

      auto actions = every_action_a_commander_can_pick(weapon);
      if (auto const* body = Game::Units::commander_definition(troop)) {
        actions.insert(signature_action(body->signature.move));
      }
      actions.erase(CombatActionId::None);
      ASSERT_FALSE(actions.empty());

      for (auto const action_id : actions) {
        for (bool const player_controlled : {true, false}) {
          Engine::Core::StandaloneEntity entity_scratch(77);
          Engine::Core::Entity& entity = entity_scratch.entity();
          auto* unit =
              entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
          auto* commander = entity.add_component<Engine::Core::CommanderComponent>();
          auto* action =
              entity.add_component<Engine::Core::RpgCommanderActionComponent>();
          ASSERT_NE(unit, nullptr);
          ASSERT_NE(commander, nullptr);
          ASSERT_NE(action, nullptr);
          unit->spawn_type = spawn;
          unit->nation_id = nation;
          commander->fpv_controlled = player_controlled;
          action->combat_action_id = static_cast<std::uint8_t>(action_id);
          action->action_running = true;
          action->normalized_action_time = 0.45F;

          HeldWeapon const carried =
              weapon_in_hand_for_context(renderer_id, *preparer, entity);
          ASSERT_NE(carried, HeldWeapon::None);
          std::uint16_t const swing = clip_a_commander_swings(*preparer, entity);
          EXPECT_EQ(weapon_a_clip_swings(swing), carried)
              << (player_controlled ? "player" : "AI") << " action " << int(action_id)
              << " plays clip " << swing << " ("
              << held_weapon_name(weapon_a_clip_swings(swing))
              << ") but the commander holds a " << held_weapon_name(carried);
        }
      }

      for (std::uint8_t variant = 0; variant < 3U; ++variant) {
        Engine::Core::StandaloneEntity entity_scratch(78);
        Engine::Core::Entity& entity = entity_scratch.entity();
        auto* unit =
            entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
        auto* attack = entity.add_component<Engine::Core::AttackComponent>();
        auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
        ASSERT_NE(unit, nullptr);
        ASSERT_NE(attack, nullptr);
        ASSERT_NE(combat_state, nullptr);
        ASSERT_NE(entity.add_component<Engine::Core::CommanderComponent>(), nullptr);
        unit->spawn_type = spawn;
        unit->nation_id = nation;
        attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
        combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
        combat_state->attack_family = melee_family;
        combat_state->attack_variant = variant;
        combat_state->state_time = 0.15F;
        combat_state->state_duration =
            Engine::Core::CombatStateComponent::k_strike_duration;

        HeldWeapon const carried =
            weapon_in_hand_for_context(renderer_id, *preparer, entity);
        ASSERT_NE(carried, HeldWeapon::None);
        std::uint16_t const swing = clip_a_commander_swings(*preparer, entity);
        EXPECT_EQ(weapon_a_clip_swings(swing), carried)
            << "RTS melee swing " << int(variant) << " plays clip " << swing << " ("
            << held_weapon_name(weapon_a_clip_swings(swing))
            << ") but the commander holds a " << held_weapon_name(carried);
      }
    }
    commanders_checked.insert(renderer_id);
  }
  EXPECT_EQ(commanders_checked.size(), roster.size())
      << "every commander has his own model";
  EXPECT_GE(commanders_checked.size(), 16U);
}

TEST(HumanoidPrepare, BuiltInArchersKeepBowVisibleWhileMoving) {
  EXPECT_GT(render_bow_mesh_count("troops/roman/archer",
                                  Game::Units::SpawnType::Archer,
                                  Game::Systems::NationID::RomanRepublic,
                                  false),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/roman/archer",
                                      Game::Units::SpawnType::Archer,
                                      Game::Systems::NationID::RomanRepublic,
                                      false),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/roman/archer",
                                  Game::Units::SpawnType::Archer,
                                  Game::Systems::NationID::RomanRepublic,
                                  true),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/roman/archer",
                                      Game::Units::SpawnType::Archer,
                                      Game::Systems::NationID::RomanRepublic,
                                      true),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/carthage/archer",
                                  Game::Units::SpawnType::Archer,
                                  Game::Systems::NationID::Carthage,
                                  false),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/carthage/archer",
                                      Game::Units::SpawnType::Archer,
                                      Game::Systems::NationID::Carthage,
                                      false),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/carthage/archer",
                                  Game::Units::SpawnType::Archer,
                                  Game::Systems::NationID::Carthage,
                                  true),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/carthage/archer",
                                      Game::Units::SpawnType::Archer,
                                      Game::Systems::NationID::Carthage,
                                      true),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/roman/horse_archer",
                                  Game::Units::SpawnType::HorseArcher,
                                  Game::Systems::NationID::RomanRepublic,
                                  false),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/roman/horse_archer",
                                      Game::Units::SpawnType::HorseArcher,
                                      Game::Systems::NationID::RomanRepublic,
                                      false),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/roman/horse_archer",
                                  Game::Units::SpawnType::HorseArcher,
                                  Game::Systems::NationID::RomanRepublic,
                                  true),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/roman/horse_archer",
                                      Game::Units::SpawnType::HorseArcher,
                                      Game::Systems::NationID::RomanRepublic,
                                      true),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/carthage/horse_archer",
                                  Game::Units::SpawnType::HorseArcher,
                                  Game::Systems::NationID::Carthage,
                                  false),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/carthage/horse_archer",
                                      Game::Units::SpawnType::HorseArcher,
                                      Game::Systems::NationID::Carthage,
                                      false),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/carthage/horse_archer",
                                  Game::Units::SpawnType::HorseArcher,
                                  Game::Systems::NationID::Carthage,
                                  true),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/carthage/horse_archer",
                                      Game::Units::SpawnType::HorseArcher,
                                      Game::Systems::NationID::Carthage,
                                      true),
            0);
}

TEST(HumanoidPrepare, BuiltInFootArchersKeepBowBakedInHold) {
  EXPECT_EQ(render_direct_bow_mesh_count("troops/roman/archer",
                                         Game::Units::SpawnType::Archer,
                                         Game::Systems::NationID::RomanRepublic,
                                         true),
            0);
  EXPECT_EQ(render_direct_bow_mesh_count("troops/carthage/archer",
                                         Game::Units::SpawnType::Archer,
                                         Game::Systems::NationID::Carthage,
                                         true),
            0);
}

TEST(HumanoidPrepare, HumanoidBpatPlaybackFollowsArcherVisibleClipState) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const roman_id = find_archetype_id("troops/roman/archer");
  ASSERT_NE(roman_id, Render::Creature::k_invalid_archetype);

  Render::GL::HumanoidAnimationContext moving_anim{};
  moving_anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  moving_anim.gait.state = Render::GL::HumanoidMotionState::Walk;
  moving_anim.gait.cycle_phase = 0.35F;
  auto const moving = humanoid_bpat_playback_for_anim(
      roman_id, Render::Creature::Bpat::k_species_humanoid, moving_anim);
  ASSERT_TRUE(moving.has_value());
  EXPECT_EQ(moving->clip_id, registry.bpat_clip(roman_id, AnimationStateId::Walk));

  Render::GL::HumanoidAnimationContext hold_anim{};
  hold_anim.inputs.is_in_hold_mode = true;
  hold_anim.inputs.hold_entry_progress = 1.0F;
  hold_anim.gait.state = Render::GL::HumanoidMotionState::Hold;
  hold_anim.gait.cycle_phase = 0.20F;
  auto const hold = humanoid_bpat_playback_for_anim(
      roman_id, Render::Creature::Bpat::k_species_humanoid, hold_anim);
  ASSERT_TRUE(hold.has_value());
  EXPECT_EQ(hold->clip_id, registry.bpat_clip(roman_id, AnimationStateId::Hold));
}

TEST(HumanoidPrepare, LocomotionOverridesStationaryActionFlagsForPlayback) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;

  auto expect_walk = [&](Render::GL::AnimationInputs anim) {
    anim.movement_state = Render::Creature::MovementAnimationState::Walk;
    auto const resolved_pose = Render::Creature::resolve_pose(anim);

    EXPECT_EQ(resolved_pose.intent, Render::Creature::PoseIntent::Walk);
    EXPECT_EQ(resolved_pose.motion_state, Render::GL::HumanoidMotionState::Walk);

    Render::GL::HumanoidAnimationContext anim_ctx{};
    anim_ctx.inputs = anim;
    anim_ctx.gait.state = resolved_pose.motion_state;
    anim_ctx.gait.cycle_phase = 0.35F;

    auto const playback = humanoid_bpat_playback_for_anim(
        archetype_id, Render::Creature::Bpat::k_species_humanoid, anim_ctx);
    ASSERT_TRUE(playback.has_value());
    EXPECT_EQ(playback->clip_id,
              registry.bpat_clip(archetype_id, AnimationStateId::Walk));
  };

  Render::GL::AnimationInputs hold_anim{};
  hold_anim.is_in_hold_mode = true;
  hold_anim.hold_entry_progress = 1.0F;
  expect_walk(hold_anim);

  Render::GL::AnimationInputs exiting_hold_anim{};
  exiting_hold_anim.is_exiting_hold = true;
  exiting_hold_anim.hold_exit_progress = 0.5F;
  expect_walk(exiting_hold_anim);

  Render::GL::AnimationInputs construct_anim{};
  construct_anim.is_constructing = true;
  construct_anim.construction_progress = 0.4F;
  expect_walk(construct_anim);

  Render::GL::AnimationInputs healing_anim{};
  healing_anim.is_healing = true;
  expect_walk(healing_anim);

  Render::GL::AnimationInputs attacking_anim{};
  attacking_anim.is_attacking = true;
  attacking_anim.is_melee = true;
  attacking_anim.attack_family = Engine::Core::CombatAttackFamily::Spear;
  expect_walk(attacking_anim);
}

TEST(HumanoidPrepare, RiderDeathPlaybackUsesMountedDeathClips) {
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  Render::GL::HumanoidAnimationContext dying_anim{};
  dying_anim.inputs.is_dying = true;
  dying_anim.inputs.death_progress = 0.5F;
  auto const dying =
      humanoid_bpat_playback_for_anim(Render::Creature::ArchetypeRegistry::k_rider_base,
                                      Render::Creature::Bpat::k_species_humanoid,
                                      dying_anim);
  ASSERT_TRUE(dying.has_value());
  EXPECT_EQ(dying->clip_id, Render::Creature::k_humanoid_die_mounted_clip);

  Render::GL::HumanoidAnimationContext dead_anim{};
  dead_anim.inputs.is_dead = true;
  dead_anim.inputs.death_progress = 1.0F;
  auto const dead =
      humanoid_bpat_playback_for_anim(Render::Creature::ArchetypeRegistry::k_rider_base,
                                      Render::Creature::Bpat::k_species_humanoid,
                                      dead_anim);
  ASSERT_TRUE(dead.has_value());
  EXPECT_EQ(dead->clip_id, Render::Creature::k_humanoid_dead_mounted_clip);
}

TEST(HumanoidPrepare, SpearAttackPlaybackUsesSpearClipFamily) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext attack_anim{};
  attack_anim.inputs.is_attacking = true;
  attack_anim.inputs.is_melee = true;
  attack_anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  attack_anim.inputs.attack_variant = 1U;
  attack_anim.gait.state = Render::GL::HumanoidMotionState::Attacking;
  attack_anim.attack_phase = 0.35F;

  auto const attack = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, attack_anim);
  ASSERT_TRUE(attack.has_value());
  EXPECT_EQ(
      attack->clip_id,
      registry.resolve_bpat_clip(archetype_id, AnimationStateId::AttackSpear, 1U));
}

TEST(HumanoidPrepare, LegacySpearPlaybackHelperKeepsHoldBaseClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  Render::GL::EntityRendererRegistry renderer_registry;
  Render::GL::register_built_in_entity_renderers(renderer_registry);
  auto const renderer = renderer_registry.get("troops/roman/spearman");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const archetype_id = find_archetype_id("troops/roman/spearman");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  Render::GL::HumanoidAnimationContext attack_anim{};
  attack_anim.inputs.is_in_hold_mode = true;
  attack_anim.inputs.hold_entry_progress = 1.0F;
  attack_anim.inputs.is_attacking = true;
  attack_anim.inputs.is_melee = true;
  attack_anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  attack_anim.inputs.attack_variant = 1U;
  attack_anim.gait.state = Render::GL::HumanoidMotionState::Hold;
  attack_anim.attack_phase = 0.35F;

  auto const attack = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, attack_anim);
  ASSERT_TRUE(attack.has_value());
  EXPECT_EQ(
      attack->clip_id,
      registry.resolve_bpat_clip(archetype_id, AnimationStateId::AttackMelee, 0U));
}

TEST(HumanoidPrepare, LegacyArcherPlaybackHelperKeepsHoldBaseClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  Render::GL::EntityRendererRegistry renderer_registry;
  Render::GL::register_built_in_entity_renderers(renderer_registry);
  auto const renderer = renderer_registry.get("troops/roman/archer");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Archer;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const archetype_id = find_archetype_id("troops/roman/archer");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  Render::GL::HumanoidAnimationContext attack_anim{};
  attack_anim.inputs.is_in_hold_mode = true;
  attack_anim.inputs.hold_entry_progress = 1.0F;
  attack_anim.inputs.is_attacking = true;
  attack_anim.inputs.is_melee = false;
  attack_anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Bow;
  attack_anim.gait.state = Render::GL::HumanoidMotionState::Hold;
  attack_anim.attack_phase = 0.35F;

  auto const attack = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, attack_anim);
  ASSERT_TRUE(attack.has_value());
  EXPECT_EQ(
      attack->clip_id,
      registry.resolve_bpat_clip(archetype_id, AnimationStateId::AttackRanged, 0U));
  EXPECT_EQ(attack->clip_id,
            registry.resolve_bpat_clip(archetype_id, AnimationStateId::Hold, 0U));
}

TEST(HumanoidPrepare, AttackRequestsUsePerSoldierVisualPhaseOffsets) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.has_seed_override = true;
  ctx.seed_override = 0x1234ABCDU;

  Engine::Core::StandaloneEntity entity_scratch(42);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->render_individuals_per_unit_override = 15;
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.time = 10.0F;
  anim.is_attacking = true;
  anim.is_melee = true;
  anim.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.attack_variant = 0U;
  anim.finisher_attack = false;
  anim.combat_phase = Render::GL::CombatAnimPhase::WindUp;
  anim.combat_phase_progress = 0.5F;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto const& requests = prep.bodies.requests();
  ASSERT_GE(requests.size(), 15U);

  std::vector<float> attack_phases;
  std::unordered_set<Render::Creature::AnimationStateId> states;
  for (auto const& request : requests) {
    states.insert(request.state);
    if (request.state == Render::Creature::AnimationStateId::AttackSword) {
      attack_phases.push_back(request.phase);
    }
  }

  EXPECT_EQ(states.size(), 1U);
  EXPECT_EQ(states.count(Render::Creature::AnimationStateId::AttackSword), 1U);
  ASSERT_GE(attack_phases.size(), 2U);
  auto const [min_phase, max_phase] =
      std::minmax_element(attack_phases.begin(), attack_phases.end());
  ASSERT_NE(min_phase, attack_phases.end());
  ASSERT_NE(max_phase, attack_phases.end());
  EXPECT_GT(*max_phase - *min_phase, 0.001F);
}

auto add_walk_motion(Engine::Core::Entity& entity,
                     float speed,
                     float direction_x = 1.0F,
                     float direction_z = 0.0F)
    -> Engine::Core::MotionPresentationComponent* {
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  if (motion == nullptr) {
    return nullptr;
  }
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_velocity = speed > 0.0F;
  motion->has_navigation_intent = true;
  motion->direction_x = direction_x;
  motion->direction_z = direction_z;
  motion->velocity_x = direction_x * speed;
  motion->velocity_z = direction_z * speed;
  motion->speed = speed;
  return motion;
}

TEST(HumanoidPrepare, MovingCombatRecoveryUsesAttackClipInsteadOfWalkClip) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 10.0F;

  Engine::Core::StandaloneEntity entity_scratch(42);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(add_walk_motion(entity, unit->speed), nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 4.0F, 0.0F);
  combat_state->animation_state = Engine::Core::CombatAnimationState::Recover;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Sword;
  combat_state->state_time = 0.18F;
  combat_state->state_duration = Engine::Core::CombatStateComponent::k_recover_duration;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_TRUE(anim.is_attacking);
  EXPECT_EQ(Render::Creature::resolve_pose_intent(anim),
            Render::Creature::PoseIntent::AttackMelee);
  EXPECT_EQ(anim.combat_phase, Render::GL::CombatAnimPhase::Recover);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto const& requests = prep.bodies.requests();
  ASSERT_FALSE(requests.empty());
  EXPECT_EQ(requests.front().state, Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, ACommandersGuardIsUpAtOnceAndARanksAtItsOwnPace) {
  auto const raised_after = [](bool commander, float seconds) {
    Engine::Core::StandaloneEntity scratch(commander ? 143U : 144U);
    Engine::Core::Entity& entity = scratch.entity();
    auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1, 12);
    unit->owner_id = 1;
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    bool* guard = nullptr;
    if (commander) {
      entity.add_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
      guard = &entity.add_component<Engine::Core::CommanderGuardComponent>()->active;
    } else {
      guard = &entity.add_component<Engine::Core::GuardModeComponent>()->active;
    }
    *guard = false;
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.entity = &entity;
    ctx.animation_time = 10.0F;
    (void)Render::GL::sample_anim_state(ctx);
    *guard = true;
    ctx.animation_time += seconds;
    return Render::GL::sample_anim_state(ctx).guard_pose_progress;
  };
  EXPECT_FLOAT_EQ(raised_after(true, 1.0F / 60.0F), 1.0F);
  EXPECT_LT(raised_after(false, 1.0F / 60.0F), 0.1F);
  EXPECT_FLOAT_EQ(raised_after(false, 2.0F), 1.0F);
}

TEST(HumanoidPrepare, CombatAdvancePreservesWalkClipWhileClosingDistance) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 10.0F;

  Engine::Core::StandaloneEntity entity_scratch(142);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(add_walk_motion(entity, unit->speed), nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 4.0F, 0.0F);
  combat_state->animation_state = Engine::Core::CombatAnimationState::Advance;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Sword;
  combat_state->state_time = 0.05F;
  combat_state->state_duration = Engine::Core::CombatStateComponent::k_advance_duration;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_TRUE(anim.is_attacking);
  EXPECT_EQ(Render::Creature::resolve_pose_intent(anim),
            Render::Creature::PoseIntent::Walk);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto const& requests = prep.bodies.requests();
  ASSERT_FALSE(requests.empty());
  EXPECT_EQ(requests.front().state, Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, FireballSpecialAttackResolvesExplicitCastIntent) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.animation_time = 8.0F;

  Engine::Core::StandaloneEntity entity_scratch(900);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* attack = entity.add_component<Engine::Core::AttackComponent>();
  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  auto* special_attack = entity.add_component<Engine::Core::SpecialAttackComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(special_attack, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::GravePriest;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Ranged;
  combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Bow;
  combat_state->state_time = 0.15F;
  combat_state->state_duration = Engine::Core::CombatStateComponent::k_strike_duration;
  special_attack->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  special_attack->use_projectile_system = true;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(anim.is_attacking);
  EXPECT_TRUE(anim.is_casting);
  EXPECT_EQ(anim.cast_kind, Render::GL::CastVisualKind::Fireball);
  EXPECT_EQ(Render::Creature::resolve_animation_intent(anim).action,
            Render::Creature::ActionIntent::Cast);
  EXPECT_EQ(Render::Creature::resolve_pose_intent(anim),
            Render::Creature::PoseIntent::Cast);
  UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;
  Render::GL::HumanoidAnimationContext anim_ctx{};
  anim_ctx.inputs = anim;
  auto const selection = resolve_humanoid_animation_selection(spec, anim_ctx, 17U);
  EXPECT_EQ(selection.state, AnimationStateId::Cast);
  ASSERT_TRUE(selection.clip_id.has_value());
  EXPECT_EQ(*selection.clip_id,
            ArchetypeRegistry::instance().bpat_clip(spec.archetype_id,
                                                    AnimationStateId::Cast));
}

TEST(HumanoidPrepare, CursedArrowSpecialAttackStaysGenericRangedIntent) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.animation_time = 8.0F;

  Engine::Core::StandaloneEntity entity_scratch(901);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* attack = entity.add_component<Engine::Core::AttackComponent>();
  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  auto* special_attack = entity.add_component<Engine::Core::SpecialAttackComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(special_attack, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::SkeletonArcher;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Ranged;
  combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Bow;
  combat_state->state_time = 0.15F;
  combat_state->state_duration = Engine::Core::CombatStateComponent::k_strike_duration;
  special_attack->projectile_kind = Game::Systems::ProjectileKind::CursedArrow;
  special_attack->use_projectile_system = true;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(anim.is_attacking);
  EXPECT_FALSE(anim.is_casting);
  EXPECT_EQ(Render::Creature::resolve_animation_intent(anim).action,
            Render::Creature::ActionIntent::AttackRanged);
  EXPECT_EQ(Render::Creature::resolve_pose_intent(anim),
            Render::Creature::PoseIntent::AttackRanged);
  EXPECT_EQ(Render::Creature::resolve_pose(anim).animation_state,
            Render::Creature::AnimationStateId::AttackBow);
}

TEST(HumanoidPrepare, MeleeLockKeepsStaleForcedDisplacementOffTheRootLayer) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 6.2F;

  Engine::Core::StandaloneEntity entity_scratch(143);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.0F, 12.0F);
  auto* attack = entity.add_component<Engine::Core::AttackComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = 99;
  motion->initialized = true;
  motion->snapshot_valid = true;
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_velocity = true;
  motion->source = Engine::Core::MotionPresentationSource::ForcedDisplacement;
  motion->direction_x = 1.0F;
  motion->direction_z = 0.0F;
  motion->velocity_x = 0.9F;
  motion->velocity_z = 0.0F;
  motion->speed = 0.9F;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_TRUE(anim.is_attacking);
  EXPECT_TRUE(anim.is_in_melee_lock);
  EXPECT_EQ(Render::Creature::resolve_pose_intent(anim),
            Render::Creature::PoseIntent::AttackSpear);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto const& requests = prep.bodies.requests();
  ASSERT_FALSE(requests.empty());
  EXPECT_EQ(requests.front().state, Render::Creature::AnimationStateId::Idle);

  EXPECT_EQ(requests.front().clip_id, Animation::k_humanoid_combat_ready_clip);
  EXPECT_FALSE(requests.front().upper_body_overlay.active());
}

TEST(HumanoidPrepare, CommandedMovementWithoutVelocityStillBuildsStride) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 3.0F;

  Engine::Core::StandaloneEntity entity_scratch(43);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.3F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 6.0F, 0.0F);
  MovementTestAccess::set_vx(*movement, 0.0F);
  MovementTestAccess::set_vz(*movement, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  transform->rotation = {0.0F, 0.0F, 0.0F};
  transform->scale = {1.0F, 1.0F, 1.0F};
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_navigation_intent = true;
  motion->has_movement_target = true;
  motion->movement_target_x = movement->get_target_x();
  motion->movement_target_z = movement->get_target_y();
  motion->speed = unit->speed;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_FALSE(anim.is_attacking);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto* humanoid_state =
      entity.get_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(humanoid_state, nullptr);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
  EXPECT_EQ(humanoid_state->locomotion.state, Render::GL::HumanoidMotionState::Walk);
  EXPECT_GT(humanoid_state->locomotion.filtered_speed, 0.0F);
  EXPECT_GT(humanoid_state->locomotion.locomotion_blend, 0.0F);
}

TEST(HumanoidPrepare, ActiveTargetMovementStillTriggersWalkAnimation) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 4.0F;

  Engine::Core::StandaloneEntity entity_scratch(44);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.2F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 8.0F, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_navigation_intent = true;
  motion->has_movement_target = true;
  motion->movement_target_x = movement->get_goal_x();
  motion->movement_target_z = movement->get_goal_y();
  motion->speed = unit->speed;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, WaypointMovementStillTriggersWalkAnimation) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 4.5F;

  Engine::Core::StandaloneEntity entity_scratch(45);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 5.0F, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_navigation_intent = true;
  motion->has_movement_target = true;
  motion->movement_target_x = movement->get_goal_x();
  motion->movement_target_z = movement->get_goal_y();
  motion->speed = unit->speed;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, VelocityOnlyMovementStillTriggersWalkAnimation) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 5.0F;

  Engine::Core::StandaloneEntity entity_scratch(46);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::set_vx(*movement, 1.4F);
  MovementTestAccess::set_vz(*movement, 0.2F);
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_velocity = true;
  motion->velocity_x = movement->get_vx();
  motion->velocity_z = movement->get_vz();
  motion->speed = std::sqrt(movement->get_vx() * movement->get_vx() +
                            movement->get_vz() * movement->get_vz());
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, ChaseIntentOutOfRangeTriggersWalkAnimation) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 5.5F;

  Engine::Core::World world;
  Engine::Core::StandaloneEntity attacker_scratch(47);
  Engine::Core::Entity& attacker = attacker_scratch.entity();
  auto* unit =
      attacker.add_component<Engine::Core::UnitComponent>(100, 100, 2.4F, 12.0F);
  auto* attack = attacker.add_component<Engine::Core::AttackComponent>();
  auto* attack_target = attacker.add_component<Engine::Core::AttackTargetComponent>();
  auto* transform = attacker.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(attack_target, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(add_walk_motion(attacker, unit->speed), nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->range = 1.5F;
  attack_target->should_chase = true;
  transform->position = {0.0F, 0.0F, 0.0F};

  auto* enemy = world.create_entity();
  ASSERT_NE(enemy, nullptr);
  auto* enemy_unit =
      enemy->add_component<Engine::Core::UnitComponent>(100, 100, 1.8F, 12.0F);
  auto* enemy_transform = enemy->add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(enemy_unit, nullptr);
  ASSERT_NE(enemy_transform, nullptr);
  enemy_unit->owner_id = 2;
  enemy_transform->position = {8.0F, 0.0F, 0.0F};
  attack_target->target_id = enemy->get_id();

  ctx.entity = &attacker;
  ctx.world = &world;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_FALSE(anim.is_attacking);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, ChaseIntentInRangePreservesAttackInsteadOfWalk) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 6.0F;

  Engine::Core::World world;
  Engine::Core::StandaloneEntity attacker_scratch(48);
  Engine::Core::Entity& attacker = attacker_scratch.entity();
  auto* unit =
      attacker.add_component<Engine::Core::UnitComponent>(100, 100, 2.4F, 12.0F);
  auto* attack = attacker.add_component<Engine::Core::AttackComponent>();
  auto* attack_target = attacker.add_component<Engine::Core::AttackTargetComponent>();
  auto* transform = attacker.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(attack_target, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->range = 1.5F;
  attack->time_since_last = 0.05F;
  attack_target->should_chase = true;
  transform->position = {0.0F, 0.0F, 0.0F};

  auto* enemy = world.create_entity();
  ASSERT_NE(enemy, nullptr);
  auto* enemy_unit =
      enemy->add_component<Engine::Core::UnitComponent>(100, 100, 1.8F, 12.0F);
  auto* enemy_transform = enemy->add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(enemy_unit, nullptr);
  ASSERT_NE(enemy_transform, nullptr);
  enemy_unit->owner_id = 2;
  enemy_transform->position = {1.0F, 0.0F, 0.0F};
  attack_target->target_id = enemy->get_id();

  ctx.entity = &attacker;
  ctx.world = &world;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_FALSE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_FALSE(anim.is_attacking);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Idle);
}

TEST(HumanoidPrepare, ActiveMoveSegmentInRangeStillTriggersWalkAnimation) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 6.1F;

  Engine::Core::World world;
  Engine::Core::StandaloneEntity attacker_scratch(148);
  Engine::Core::Entity& attacker = attacker_scratch.entity();
  auto* unit =
      attacker.add_component<Engine::Core::UnitComponent>(100, 100, 2.4F, 12.0F);
  auto* movement = attacker.add_component<Engine::Core::MovementComponent>();
  auto* attack = attacker.add_component<Engine::Core::AttackComponent>();
  auto* attack_target = attacker.add_component<Engine::Core::AttackTargetComponent>();
  auto* transform = attacker.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(attack_target, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(add_walk_motion(attacker, 0.05F), nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->range = 1.5F;
  attack_target->should_chase = true;
  MovementTestAccess::walk_to(attacker, 0.6F, 0.0F);
  MovementTestAccess::set_vx(*movement, 0.05F);
  MovementTestAccess::set_vz(*movement, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};

  auto* enemy = world.create_entity();
  ASSERT_NE(enemy, nullptr);
  auto* enemy_unit =
      enemy->add_component<Engine::Core::UnitComponent>(100, 100, 1.8F, 12.0F);
  auto* enemy_transform = enemy->add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(enemy_unit, nullptr);
  ASSERT_NE(enemy_transform, nullptr);
  enemy_unit->owner_id = 2;
  enemy_transform->position = {1.0F, 0.0F, 0.0F};
  attack_target->target_id = enemy->get_id();

  ctx.entity = &attacker;
  ctx.world = &world;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_FALSE(anim.is_attacking);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, MotionSnapshotDrivesWalkWithoutMovementComponentIntent) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 6.2F;

  Engine::Core::StandaloneEntity entity_scratch(149);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.4F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->initialized = true;
  motion->snapshot_valid = true;
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_velocity = true;
  motion->source = Engine::Core::MotionPresentationSource::ForcedDisplacement;
  motion->direction_x = 1.0F;
  motion->direction_z = 0.0F;
  motion->velocity_x = 1.2F;
  motion->velocity_z = 0.0F;
  motion->speed = 1.2F;

  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_TRUE(anim.visual_movement.is_authoritative);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, SampledMovementSnapshotDrivesPreparationAfterIntentClears) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 6.5F;

  Engine::Core::StandaloneEntity entity_scratch(49);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.3F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = add_walk_motion(entity, unit->speed);
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 7.0F, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  ASSERT_TRUE(anim.visual_movement.is_authoritative);
  ASSERT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));

  movement->stop();

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto* humanoid_state =
      entity.get_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(humanoid_state, nullptr);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
  EXPECT_EQ(humanoid_state->locomotion.state, Render::GL::HumanoidMotionState::Walk);
  EXPECT_GT(humanoid_state->locomotion.filtered_speed, 0.0F);
}

TEST(HumanoidPrepare, IdleAnimationOverrideSuppressesLiveMovementIntent) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 7.0F;

  Engine::Core::StandaloneEntity entity_scratch(50);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.0F, 12.0F);
  auto* movement = entity.add_component<Engine::Core::MovementComponent>();
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  MovementTestAccess::walk_to(entity, 9.0F, 0.0F);
  transform->position = {0.0F, 0.0F, 0.0F};
  ctx.entity = &entity;

  Render::GL::AnimationInputs override_anim{};
  override_anim.time = ctx.animation_time;
  override_anim.movement_state = Render::Creature::MovementAnimationState::Idle;
  ctx.animation_override = &override_anim;

  auto const anim = Render::GL::sample_anim_state(ctx);
  ASSERT_TRUE(anim.visual_movement.is_authoritative);
  EXPECT_FALSE(Render::Creature::is_moving_animation(anim.movement_state));

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Idle);
}

TEST(HumanoidPrepare, MovingAnimationOverrideBuildsStrideWithoutLiveIntent) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 7.5F;

  Engine::Core::StandaloneEntity entity_scratch(51);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.0F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  transform->position = {0.0F, 0.0F, 0.0F};
  transform->rotation = {0.0F, 0.0F, 0.0F};
  ctx.entity = &entity;

  Render::GL::AnimationInputs override_anim{};
  override_anim.time = ctx.animation_time;
  override_anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  ctx.animation_override = &override_anim;

  auto const anim = Render::GL::sample_anim_state(ctx);
  ASSERT_TRUE(anim.visual_movement.is_authoritative);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_GT(anim.visual_movement.speed_hint, 0.0F);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare, MovingAnimationOverrideWithoutEntityBuildsAuthoritativeStride) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 8.0F;

  Render::GL::AnimationInputs override_anim{};
  override_anim.time = ctx.animation_time;
  override_anim.movement_state = Render::Creature::MovementAnimationState::Run;
  ctx.animation_override = &override_anim;

  auto const anim = Render::GL::sample_anim_state(ctx);
  ASSERT_TRUE(anim.visual_movement.is_authoritative);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_TRUE(Render::Creature::is_running_animation(anim.movement_state));
  EXPECT_GT(anim.visual_movement.speed_hint, 0.0F);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Run);
}

TEST(HumanoidPrepare, CommanderFpvAttacksKeepAuthoredClipPhaseMapping) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;

  Engine::Core::StandaloneEntity entity_scratch(42);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.time = 10.0F;
  anim.is_attacking = true;
  anim.is_melee = true;
  anim.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.attack_variant = 0U;
  anim.combat_phase = Render::GL::CombatAnimPhase::WindUp;
  anim.combat_phase_progress = 0.5F;

  Render::Humanoid::HumanoidPreparation base_prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), base_prep);
  auto const& base_requests = base_prep.bodies.requests();
  ASSERT_FALSE(base_requests.empty());

  auto* commander = entity.add_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander, nullptr);
  commander->fpv_controlled = true;
  commander->combo_step = 1;
  anim.attack_variant = 1U;
  anim.finisher_attack = true;

  Render::Humanoid::HumanoidPreparation commander_prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), commander_prep);
  auto const& commander_requests = commander_prep.bodies.requests();
  ASSERT_FALSE(commander_requests.empty());

  EXPECT_FLOAT_EQ(commander_requests.front().phase, base_requests.front().phase);
}

TEST(HumanoidPrepare, StationaryCommanderGuardUsesHoldClipButMovingGuardKeepsWalkClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  Render::GL::EntityRendererRegistry renderer_registry;
  Render::GL::register_built_in_entity_renderers(renderer_registry);
  auto const renderer = renderer_registry.get("troops/roman/swordsman");
  ASSERT_TRUE(static_cast<bool>(renderer));
  if (renderer) {
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.force_single_soldier = true;
    ctx.allow_template_cache = false;

    Engine::Core::StandaloneEntity entity_scratch(1);
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    ASSERT_NE(unit, nullptr);
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    unit->nation_id = Game::Systems::NationID::RomanRepublic;
    ctx.entity = &entity;

    CountingSubmitter sink;
    renderer(ctx, sink);
    ASSERT_GT(sink.rigged_calls, 0);
  }

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const roman_id = find_archetype_id("troops/roman/swordsman");
  ASSERT_NE(roman_id, Render::Creature::k_invalid_archetype);

  Render::GL::HumanoidAnimationContext guard_idle{};
  guard_idle.inputs.is_guarding = true;
  guard_idle.inputs.is_commander = true;
  guard_idle.inputs.guard_pose_progress = 1.0F;
  guard_idle.gait.state = Render::GL::HumanoidMotionState::Idle;
  auto const idle_playback = humanoid_bpat_playback_for_anim(
      roman_id, Render::Creature::Bpat::k_species_humanoid, guard_idle);
  ASSERT_TRUE(idle_playback.has_value());
  EXPECT_EQ(idle_playback->clip_id, Animation::k_humanoid_hold_clip);

  Render::GL::HumanoidAnimationContext guard_walk{};
  guard_walk.inputs.is_guarding = true;
  guard_walk.inputs.guard_pose_progress = 1.0F;
  guard_walk.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  guard_walk.gait.state = Render::GL::HumanoidMotionState::Walk;
  guard_walk.gait.cycle_phase = 0.35F;
  auto const walk_playback = humanoid_bpat_playback_for_anim(
      roman_id, Render::Creature::Bpat::k_species_humanoid, guard_walk);
  ASSERT_TRUE(walk_playback.has_value());
  EXPECT_EQ(walk_playback->clip_id,
            registry.bpat_clip(roman_id, AnimationStateId::Walk));
}

TEST(HumanoidPrepare, GuardStanceForSwordAssetKeepsSwordCreatureAsset) {
  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::Pipeline::UnitVisualSpec spec)
        : Render::GL::HumanoidRendererBase(std::move(spec)) {}
  };

  auto const archetype_id = find_archetype_id("troops/roman/swordsman");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  Render::Creature::Pipeline::UnitVisualSpec spec{};
  spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
  spec.debug_name = "tests/guard_sword_asset_switch";
  spec.archetype_id = archetype_id;
  spec.creature_asset_id = Render::Creature::Pipeline::k_humanoid_sword_asset;
  FixedSpecRenderer const owner(spec);

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Render::GL::AnimationInputs anim{};
  anim.is_guarding = true;
  anim.guard_pose_progress = 1.0F;
  anim.shield_formation_pose = Render::GL::ShieldFormationPose::RomanFront;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_EQ(prep.bodies.requests().size(), 1U);
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Hold);
  EXPECT_EQ(prep.bodies.requests().front().creature_asset_id,
            Render::Creature::Pipeline::k_humanoid_sword_asset);
}

TEST(HumanoidPrepare, GuardKeepsTheSameShieldWhileMovingAndStopping) {
  constexpr std::uint8_t k_base_role = 6;
  std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{
      Render::GL::roman_scutum_make_static_attachment(k_base_role),
  };
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const base_archetype = registry.register_unit_archetype(
      "tests/guard_shield_base",
      Render::Creature::Pipeline::CreatureKind::Humanoid,
      attachments);
  ASSERT_NE(base_archetype, Render::Creature::k_invalid_archetype);

  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/guard_shield_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  FixedSpecRenderer const owner(base_archetype);
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Render::GL::AnimationInputs const base_anim{};
  Render::Humanoid::HumanoidPreparation base_prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, base_anim, test_runtime(0U), base_prep);
  ASSERT_EQ(base_prep.bodies.requests().size(), 1U);
  EXPECT_EQ(base_prep.bodies.requests().front().archetype, base_archetype);

  Render::GL::AnimationInputs guard_anim{};
  guard_anim.is_guarding = true;
  guard_anim.guard_pose_progress = 1.0F;
  Render::Humanoid::HumanoidPreparation guard_prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, guard_anim, test_runtime(0U), guard_prep);
  ASSERT_EQ(guard_prep.bodies.requests().size(), 1U);
  auto const guard_archetype = guard_prep.bodies.requests().front().archetype;
  EXPECT_EQ(guard_archetype, base_archetype);

  auto const* base_desc = registry.get(base_archetype);
  auto const* guard_desc = registry.get(guard_archetype);
  ASSERT_NE(base_desc, nullptr);
  ASSERT_NE(guard_desc, nullptr);
  ASSERT_EQ(base_desc->bake_attachment_count, 1U);
  ASSERT_EQ(guard_desc->bake_attachment_count, 1U);
  EXPECT_TRUE(Render::Creature::static_attachment_equal(
      base_desc->bake_attachments.front(), guard_desc->bake_attachments.front()));

  Render::GL::AnimationInputs moving_guard_anim = guard_anim;
  moving_guard_anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  Render::Humanoid::HumanoidPreparation moving_guard_prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, moving_guard_anim, test_runtime(0U), moving_guard_prep);
  ASSERT_EQ(moving_guard_prep.bodies.requests().size(), 1U);
  EXPECT_EQ(moving_guard_prep.bodies.requests().front().archetype, base_archetype);
}

TEST(HumanoidPrepare, GuardShieldFormationFacesRomanAndCarthageShieldsOutward) {
  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/guard_shield_facing_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  auto& registry = Render::Creature::ArchetypeRegistry::instance();

  auto const guard_forward_for_pose =
      [&](std::string_view debug_name,
          const Render::Creature::StaticAttachmentSpec& attachment,
          Render::GL::ShieldFormationPose pose) {
        std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{attachment};
        auto const base_archetype = registry.register_unit_archetype(
            debug_name,
            Render::Creature::Pipeline::CreatureKind::Humanoid,
            attachments);
        EXPECT_NE(base_archetype, Render::Creature::k_invalid_archetype);
        if (base_archetype == Render::Creature::k_invalid_archetype) {
          return QVector3D{};
        }

        FixedSpecRenderer const owner(base_archetype);
        Render::GL::DrawContext ctx{};
        ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
        ctx.force_single_soldier = true;
        ctx.allow_template_cache = false;

        Render::GL::AnimationInputs anim{};
        anim.is_guarding = true;
        anim.guard_pose_progress = 1.0F;
        anim.shield_formation_pose = pose;

        Render::Humanoid::HumanoidPreparation prep;
        Render::Humanoid::prepare_humanoid_instances(
            owner, ctx, anim, test_runtime(0U), prep);
        EXPECT_EQ(prep.bodies.requests().size(), 1U);
        if (prep.bodies.requests().size() != 1U) {
          return QVector3D{};
        }

        auto const guard_archetype = prep.bodies.requests().front().archetype;
        auto const* guard_desc = registry.get(guard_archetype);
        EXPECT_NE(guard_desc, nullptr);
        if (guard_desc == nullptr) {
          return QVector3D{};
        }
        EXPECT_EQ(guard_desc->bake_attachment_count, 1U);
        if (guard_desc->bake_attachment_count != 1U) {
          return QVector3D{};
        }
        return guard_desc->bake_attachments.front()
            .local_offset.column(2)
            .toVector3D()
            .normalized();
      };

  QVector3D const roman_forward =
      guard_forward_for_pose("tests/guard_shield_facing_roman",
                             Render::GL::roman_scutum_make_static_attachment(0U),
                             Render::GL::ShieldFormationPose::RomanFront);
  EXPECT_GT(QVector3D::dotProduct(roman_forward, QVector3D(0.0F, 0.0F, 1.0F)), 0.6F);

  QVector3D const carthage_forward =
      guard_forward_for_pose("tests/guard_shield_facing_carthage",
                             Render::GL::carthage_shield_make_static_attachment(
                                 Render::GL::CarthageShieldConfig{}, 0U),
                             Render::GL::ShieldFormationPose::CarthageFront);
  EXPECT_GT(QVector3D::dotProduct(carthage_forward, QVector3D(0.0F, 0.0F, 1.0F)), 0.4F);
}

TEST(HumanoidPrepare, CommanderGuardReusesNationShieldFormationArchetype) {
  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/commander_guard_shared_pose_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  auto& registry = Render::Creature::ArchetypeRegistry::instance();

  auto const expect_commander_pose =
      [&](std::string_view debug_name,
          Game::Systems::NationID nation_id,
          const Render::Creature::StaticAttachmentSpec& attachment,
          Render::GL::ShieldFormationPose expected_pose) {
        std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{attachment};
        auto const base_archetype = registry.register_unit_archetype(
            debug_name,
            Render::Creature::Pipeline::CreatureKind::Humanoid,
            attachments);
        ASSERT_NE(base_archetype, Render::Creature::k_invalid_archetype);

        FixedSpecRenderer const owner(base_archetype);

        Render::GL::DrawContext commander_ctx{};
        commander_ctx.force_single_soldier = true;
        commander_ctx.allow_template_cache = false;

        Engine::Core::StandaloneEntity commander_entity_scratch(1);
        Engine::Core::Entity& commander_entity = commander_entity_scratch.entity();
        auto* unit = commander_entity.add_component<Engine::Core::UnitComponent>(
            100, 100, 1.0F, 12.0F);
        ASSERT_NE(unit, nullptr);
        unit->spawn_type = Game::Units::SpawnType::RomanFieldCommander;
        unit->nation_id = nation_id;
        ASSERT_NE(commander_entity.add_component<Engine::Core::CommanderComponent>(),
                  nullptr);
        commander_ctx.entity = &commander_entity;

        Render::GL::AnimationInputs commander_anim{};
        commander_anim.is_guarding = true;
        commander_anim.guard_pose_progress = 1.0F;

        Render::Humanoid::HumanoidPreparation commander_prep;
        Render::Humanoid::prepare_humanoid_instances(
            owner, commander_ctx, commander_anim, test_runtime(0U), commander_prep);
        ASSERT_EQ(commander_prep.bodies.requests().size(), 1U);

        Render::GL::DrawContext explicit_ctx{};
        explicit_ctx.force_single_soldier = true;
        explicit_ctx.allow_template_cache = false;

        Render::GL::AnimationInputs explicit_anim = commander_anim;
        explicit_anim.shield_formation_pose = expected_pose;

        Render::Humanoid::HumanoidPreparation explicit_prep;
        Render::Humanoid::prepare_humanoid_instances(
            owner, explicit_ctx, explicit_anim, test_runtime(0U), explicit_prep);
        ASSERT_EQ(explicit_prep.bodies.requests().size(), 1U);

        EXPECT_EQ(commander_prep.bodies.requests().front().archetype,
                  explicit_prep.bodies.requests().front().archetype);
      };

  expect_commander_pose("tests/commander_guard_shared_pose_roman",
                        Game::Systems::NationID::RomanRepublic,
                        Render::GL::roman_scutum_make_static_attachment(0U),
                        Render::GL::ShieldFormationPose::RomanFront);
  expect_commander_pose("tests/commander_guard_shared_pose_carthage",
                        Game::Systems::NationID::Carthage,
                        Render::GL::carthage_shield_make_static_attachment(
                            Render::GL::CarthageShieldConfig{}, 0U),
                        Render::GL::ShieldFormationPose::CarthageFront);
}

TEST(HumanoidPrepare, ShieldBearingGuardFallsBackToNationFrontFormationPose) {
  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/shield_guard_fallback_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  auto& registry = Render::Creature::ArchetypeRegistry::instance();

  auto const expect_guard_fallback =
      [&](std::string_view debug_name,
          Game::Systems::NationID nation_id,
          const Render::Creature::StaticAttachmentSpec& attachment,
          Render::GL::ShieldFormationPose expected_pose) {
        std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{attachment};
        auto const base_archetype = registry.register_unit_archetype(
            debug_name,
            Render::Creature::Pipeline::CreatureKind::Humanoid,
            attachments);
        ASSERT_NE(base_archetype, Render::Creature::k_invalid_archetype);

        FixedSpecRenderer const owner(base_archetype);

        Render::GL::DrawContext guard_ctx{};
        guard_ctx.force_single_soldier = true;
        guard_ctx.allow_template_cache = false;

        Engine::Core::StandaloneEntity entity_scratch(1);
        Engine::Core::Entity& entity = entity_scratch.entity();
        auto* unit =
            entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
        ASSERT_NE(unit, nullptr);
        unit->spawn_type = Game::Units::SpawnType::Swordsman;
        unit->nation_id = nation_id;
        guard_ctx.entity = &entity;

        Render::GL::AnimationInputs guard_anim{};
        guard_anim.is_guarding = true;
        guard_anim.guard_pose_progress = 1.0F;

        Render::Humanoid::HumanoidPreparation guard_prep;
        Render::Humanoid::prepare_humanoid_instances(
            owner, guard_ctx, guard_anim, test_runtime(0U), guard_prep);
        ASSERT_EQ(guard_prep.bodies.requests().size(), 1U);

        Render::GL::DrawContext explicit_ctx{};
        explicit_ctx.force_single_soldier = true;
        explicit_ctx.allow_template_cache = false;

        Render::GL::AnimationInputs explicit_anim = guard_anim;
        explicit_anim.shield_formation_pose = expected_pose;

        Render::Humanoid::HumanoidPreparation explicit_prep;
        Render::Humanoid::prepare_humanoid_instances(
            owner, explicit_ctx, explicit_anim, test_runtime(0U), explicit_prep);
        ASSERT_EQ(explicit_prep.bodies.requests().size(), 1U);

        EXPECT_EQ(guard_prep.bodies.requests().front().archetype,
                  explicit_prep.bodies.requests().front().archetype);
      };

  expect_guard_fallback("tests/shield_guard_fallback_roman",
                        Game::Systems::NationID::RomanRepublic,
                        Render::GL::roman_scutum_make_static_attachment(0U),
                        Render::GL::ShieldFormationPose::RomanFront);
  expect_guard_fallback("tests/shield_guard_fallback_carthage",
                        Game::Systems::NationID::Carthage,
                        Render::GL::carthage_shield_make_static_attachment(
                            Render::GL::CarthageShieldConfig{}, 0U),
                        Render::GL::ShieldFormationPose::CarthageFront);
}

TEST(HumanoidPrepare, FormationSamplingBlendsRomanInfantryShieldGuardInAndOut) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(81);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  auto* persistent =
      entity.add_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(persistent, nullptr);
  auto* formation_mode = entity.add_component<Engine::Core::FormationModeComponent>();
  ASSERT_NE(formation_mode, nullptr);
  formation_mode->active = true;
  ctx.entity = &entity;

  ctx.animation_time = 1.0F;
  auto const enter_start = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(enter_start.is_guarding);
  EXPECT_FALSE(enter_start.is_exiting_guard);
  EXPECT_FLOAT_EQ(enter_start.guard_pose_progress, 0.0F);

  ctx.animation_time = 1.75F;
  auto const enter_mid = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(enter_mid.is_guarding);
  EXPECT_FALSE(enter_mid.is_exiting_guard);
  EXPECT_NEAR(enter_mid.guard_pose_progress,
              0.75F / Engine::Core::Defaults::k_guard_enter_duration,
              1.0e-3F);

  ctx.animation_time = 3.25F;
  auto const fully_braced = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(fully_braced.is_guarding);
  EXPECT_FALSE(fully_braced.is_exiting_guard);
  EXPECT_FLOAT_EQ(fully_braced.guard_pose_progress, 1.0F);

  formation_mode->active = false;
  ctx.animation_time = 4.25F;
  auto const exit_mid = Render::GL::sample_anim_state(ctx);
  EXPECT_FALSE(exit_mid.is_guarding);
  EXPECT_TRUE(exit_mid.is_exiting_guard);
  EXPECT_NEAR(exit_mid.guard_pose_progress,
              1.0F - (1.0F / Engine::Core::Defaults::k_guard_exit_duration),
              1.0e-3F);
}

TEST(HumanoidPrepare, HoldSamplingBlendsKneelInAndOutFromVisualState) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(82);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* persistent =
      entity.add_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(persistent, nullptr);
  auto* hold_mode = entity.add_component<Engine::Core::HoldModeComponent>();
  ASSERT_NE(hold_mode, nullptr);
  hold_mode->active = true;
  hold_mode->kneel_entry_progress = 1.0F;
  hold_mode->kneel_duration = 1.5F;
  hold_mode->stand_up_duration = 2.0F;
  ctx.entity = &entity;

  ctx.animation_time = 1.0F;
  auto const enter_start = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(enter_start.is_in_hold_mode);
  EXPECT_FALSE(enter_start.is_exiting_hold);
  EXPECT_FLOAT_EQ(enter_start.hold_entry_progress, 0.0F);

  ctx.animation_time = 1.75F;
  auto const enter_mid = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(enter_mid.is_in_hold_mode);
  EXPECT_FALSE(enter_mid.is_exiting_hold);
  EXPECT_NEAR(enter_mid.hold_entry_progress, 0.5F, 1.0e-3F);

  ctx.animation_time = 2.50F;
  auto const fully_knelt = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(fully_knelt.is_in_hold_mode);
  EXPECT_FALSE(fully_knelt.is_exiting_hold);
  EXPECT_FLOAT_EQ(fully_knelt.hold_entry_progress, 1.0F);

  hold_mode->begin_exit();
  ctx.animation_time = 3.50F;
  auto const exit_mid = Render::GL::sample_anim_state(ctx);
  EXPECT_FALSE(exit_mid.is_in_hold_mode);
  EXPECT_TRUE(exit_mid.is_exiting_hold);
  EXPECT_NEAR(exit_mid.hold_exit_progress, 0.5F, 1.0e-3F);
  EXPECT_NEAR(Render::GL::hold_transition_amount(exit_mid), 0.5F, 1.0e-3F);
}

TEST(HumanoidPrepare, HeldSpearAndBowAttacksKeepPersistentKneelingState) {
  std::array const families{Engine::Core::CombatAttackFamily::Spear,
                            Engine::Core::CombatAttackFamily::Bow};
  std::array const spawn_types{Game::Units::SpawnType::Spearman,
                               Game::Units::SpawnType::Archer};
  for (std::size_t index = 0; index < families.size(); ++index) {
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.allow_template_cache = false;

    Engine::Core::StandaloneEntity entity_scratch(820 + index);
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit = entity.add_component<Engine::Core::UnitComponent>();
    ASSERT_NE(unit, nullptr);
    unit->spawn_type = spawn_types[index];
    ASSERT_NE(entity.add_component<Render::Creature::HumanoidAnimationStateComponent>(),
              nullptr);
    auto* hold_mode = entity.add_component<Engine::Core::HoldModeComponent>();
    ASSERT_NE(hold_mode, nullptr);
    hold_mode->active = true;
    hold_mode->kneel_entry_progress = 1.0F;
    hold_mode->kneel_duration = 1.0F;
    auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
    ASSERT_NE(combat_state, nullptr);
    ctx.entity = &entity;

    ctx.animation_time = 1.0F;
    (void)Render::GL::sample_anim_state(ctx);
    ctx.animation_time = 2.0F;
    auto const fully_knelt = Render::GL::sample_anim_state(ctx);
    ASSERT_TRUE(fully_knelt.is_in_hold_mode);
    ASSERT_FLOAT_EQ(fully_knelt.hold_entry_progress, 1.0F);

    combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
    combat_state->attack_family = families[index];
    combat_state->state_time = 0.05F;
    combat_state->state_duration =
        Engine::Core::CombatStateComponent::k_strike_duration;
    ctx.animation_time = 2.25F;
    auto const attacking = Render::GL::sample_anim_state(ctx);

    EXPECT_TRUE(attacking.is_attacking);
    EXPECT_EQ(attacking.attack_family, families[index]);
    EXPECT_TRUE(attacking.is_in_hold_mode);
    EXPECT_FALSE(attacking.is_exiting_hold);
    EXPECT_FLOAT_EQ(attacking.hold_entry_progress, 1.0F);
  }
}

TEST(HumanoidPrepare, FormationGuardDoesNotBuildHiddenKneelWhileAttacking) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(83);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::Carthage;
  ASSERT_NE(entity.add_component<Render::Creature::HumanoidAnimationStateComponent>(),
            nullptr);
  auto* formation_mode = entity.add_component<Engine::Core::FormationModeComponent>();
  ASSERT_NE(formation_mode, nullptr);
  formation_mode->active = true;
  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(combat_state, nullptr);
  combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Sword;
  combat_state->state_time = 0.05F;
  combat_state->state_duration = Engine::Core::CombatStateComponent::k_strike_duration;
  ctx.entity = &entity;

  ctx.animation_time = 1.0F;
  auto const attack_start = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(attack_start.is_attacking);
  EXPECT_FALSE(attack_start.is_guarding);
  EXPECT_FLOAT_EQ(attack_start.guard_pose_progress, 0.0F);

  ctx.animation_time = 2.5F;
  auto const attack_later = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(attack_later.is_attacking);
  EXPECT_FALSE(attack_later.is_guarding);
  EXPECT_FLOAT_EQ(attack_later.guard_pose_progress, 0.0F);

  combat_state->animation_state = Engine::Core::CombatAnimationState::Idle;
  ctx.animation_time = 2.75F;
  auto const guard_enter = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(guard_enter.is_guarding);
  EXPECT_FALSE(guard_enter.is_exiting_guard);
  EXPECT_GT(guard_enter.guard_pose_progress, 0.0F);
  EXPECT_LT(guard_enter.guard_pose_progress, 1.0F);
}

TEST(HumanoidPrepare, ExplicitSpearBraceFeedsGuardAnimationState) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(830);
  Engine::Core::Entity& entity = entity_scratch.entity();
  ASSERT_NE(entity.add_component<Render::Creature::HumanoidAnimationStateComponent>(),
            nullptr);
  auto* brace = entity.add_component<Engine::Core::SpearBraceComponent>();
  ASSERT_NE(brace, nullptr);
  brace->requested = true;
  brace->pose_progress = 0.5F;
  ctx.entity = &entity;

  ctx.animation_time = 1.0F;
  auto const enter_start = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(enter_start.is_guarding);
  EXPECT_FALSE(enter_start.is_exiting_guard);

  ctx.animation_time = 1.75F;
  auto const enter_mid = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(enter_mid.is_guarding);
  EXPECT_GT(enter_mid.guard_pose_progress, 0.0F);

  brace->requested = false;
  brace->active = false;
  ctx.animation_time = 2.0F;
  auto const exit = Render::GL::sample_anim_state(ctx);
  EXPECT_FALSE(exit.is_guarding);
  EXPECT_TRUE(exit.is_exiting_guard);
}

TEST(HumanoidPrepare, MeleeAttackSmoothlyExitsExistingHoldKneel) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(84);
  Engine::Core::Entity& entity = entity_scratch.entity();
  ASSERT_NE(entity.add_component<Render::Creature::HumanoidAnimationStateComponent>(),
            nullptr);
  auto* hold_mode = entity.add_component<Engine::Core::HoldModeComponent>();
  ASSERT_NE(hold_mode, nullptr);
  hold_mode->active = true;
  hold_mode->kneel_entry_progress = 1.0F;
  hold_mode->kneel_duration = 1.0F;
  hold_mode->stand_up_duration = 2.0F;
  auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(combat_state, nullptr);
  ctx.entity = &entity;

  ctx.animation_time = 1.0F;
  (void)Render::GL::sample_anim_state(ctx);
  ctx.animation_time = 2.0F;
  auto const fully_knelt = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(fully_knelt.is_in_hold_mode);
  EXPECT_FLOAT_EQ(Render::GL::hold_transition_amount(fully_knelt), 1.0F);

  combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
  combat_state->attack_family = Engine::Core::CombatAttackFamily::Sword;
  combat_state->state_time = 0.05F;
  combat_state->state_duration = Engine::Core::CombatStateComponent::k_strike_duration;
  ctx.animation_time = 2.5F;
  auto const melee_exit = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(melee_exit.is_attacking);
  EXPECT_FALSE(melee_exit.is_in_hold_mode);
  EXPECT_TRUE(melee_exit.is_exiting_hold);

  EXPECT_NEAR(Render::GL::hold_transition_amount(melee_exit), 0.84375F, 1.0e-3F);
}

TEST(HumanoidPrepare, FormationUsesTheIssuedShieldThroughEveryRankChange) {
  constexpr std::uint8_t k_base_role = 6;
  std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{
      Render::GL::roman_scutum_make_static_attachment(k_base_role),
  };
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const base_archetype = registry.register_unit_archetype(
      "tests/formation_guard_shield_base",
      Render::Creature::Pipeline::CreatureKind::Humanoid,
      attachments);
  ASSERT_NE(base_archetype, Render::Creature::k_invalid_archetype);

  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/formation_guard_shield_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  auto collect_archetypes = [&](Game::Systems::NationID nation_id) {
    FixedSpecRenderer const owner(base_archetype);
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.force_single_soldier = false;
    ctx.allow_template_cache = false;

    Engine::Core::StandaloneEntity entity_scratch(
        nation_id == Game::Systems::NationID::RomanRepublic ? 101 : 102);
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    EXPECT_NE(unit, nullptr);
    if (unit == nullptr) {
      return std::unordered_set<Render::Creature::ArchetypeId>{};
    }
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    unit->nation_id = nation_id;
    unit->render_individuals_per_unit_override = 15;
    auto* formation_mode = entity.add_component<Engine::Core::FormationModeComponent>();
    EXPECT_NE(formation_mode, nullptr);
    if (formation_mode == nullptr) {
      return std::unordered_set<Render::Creature::ArchetypeId>{};
    }
    formation_mode->active = true;

    auto* layout = entity.add_component<Engine::Core::UnitLayoutStateComponent>();
    EXPECT_NE(layout, nullptr);
    if (layout == nullptr) {
      return std::unordered_set<Render::Creature::ArchetypeId>{};
    }
    layout->state =
        static_cast<std::uint8_t>(Game::Formation::UnitLayoutState::Defensive);
    layout->phase = static_cast<std::uint8_t>(Game::Formation::LayoutPhase::Formed);
    layout->transition_progress = 1.0F;
    ctx.entity = &entity;

    Render::GL::AnimationInputs guard_anim{};
    guard_anim.is_guarding = true;
    guard_anim.guard_pose_progress = 1.0F;
    guard_anim.defensive_layout_amount = 1.0F;
    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, guard_anim, test_runtime(0U), prep);

    std::unordered_set<Render::Creature::ArchetypeId> archetypes;
    for (const auto& req : prep.bodies.requests()) {
      archetypes.insert(req.archetype);
    }
    return archetypes;
  };

  auto const roman_archetypes =
      collect_archetypes(Game::Systems::NationID::RomanRepublic);
  auto const carthage_archetypes =
      collect_archetypes(Game::Systems::NationID::Carthage);

  EXPECT_EQ(roman_archetypes.size(), 1U);
  EXPECT_EQ(carthage_archetypes.size(), 1U)
      << "the flank turns in the animation, keeping the same grip as the centre";
  EXPECT_EQ(roman_archetypes.count(base_archetype), 1U);
  EXPECT_EQ(carthage_archetypes.count(base_archetype), 1U);
}

TEST(AnimationCoreGuardManifest, TheTestudoOwnsAContiguousBakedClipBlock) {

  EXPECT_EQ(Animation::k_humanoid_testudo_front_clip,
            Animation::k_humanoid_testudo_first_clip);
  EXPECT_EQ(Animation::k_humanoid_testudo_top_clip,
            Animation::k_humanoid_testudo_first_clip + 1U);
  EXPECT_EQ(Animation::k_humanoid_testudo_left_clip,
            Animation::k_humanoid_testudo_first_clip + 2U);
  EXPECT_EQ(Animation::k_humanoid_testudo_right_clip,
            Animation::k_humanoid_testudo_first_clip + 3U);
  EXPECT_EQ(Animation::k_humanoid_testudo_rear_clip,
            Animation::k_humanoid_testudo_first_clip + 4U);
  EXPECT_EQ(Animation::k_humanoid_testudo_clip_count, 5U);
  EXPECT_LT(Animation::k_humanoid_testudo_rear_clip, Animation::k_humanoid_clip_count)
      << "the testudo block must fit inside the baked clip table";
}

TEST(AnimationCoreGuardManifest, CarthageShieldWallOwnsDistinctBakedPoses) {
  EXPECT_EQ(Animation::k_humanoid_carthage_shield_wall_front_clip,
            Animation::k_humanoid_carthage_shield_wall_first_clip);
  EXPECT_EQ(Animation::k_humanoid_carthage_shield_wall_left_clip,
            Animation::k_humanoid_carthage_shield_wall_first_clip + 1U);
  EXPECT_EQ(Animation::k_humanoid_carthage_shield_wall_right_clip,
            Animation::k_humanoid_carthage_shield_wall_first_clip + 2U);
  EXPECT_EQ(Animation::k_humanoid_carthage_shield_wall_clip_count, 3U);
  EXPECT_LT(Animation::k_humanoid_carthage_shield_wall_right_clip,
            Animation::k_humanoid_clip_count);
}

TEST(AnimationCoreGuardManifest, EveryTestudoSlotGetsTheShieldFacingItsPositionNeeds) {
  using Animation::FormationShieldFacing;
  using Animation::resolve_formation_shield_facing;

  EXPECT_EQ(resolve_formation_shield_facing(3, 2, 4, 5), FormationShieldFacing::Front);
  EXPECT_EQ(resolve_formation_shield_facing(0, 2, 4, 5), FormationShieldFacing::Rear);
  EXPECT_EQ(resolve_formation_shield_facing(1, 0, 4, 5), FormationShieldFacing::Left);
  EXPECT_EQ(resolve_formation_shield_facing(2, 4, 4, 5), FormationShieldFacing::Right);
  EXPECT_EQ(resolve_formation_shield_facing(1, 2, 4, 5), FormationShieldFacing::Top);

  EXPECT_EQ(resolve_formation_shield_facing(0, 0, 1, 1), FormationShieldFacing::Front)
      << "a lone man presents to the front rather than roofing over himself";
}

TEST(AnimationCoreGuardManifest, TheShellFacesShieldsOutwardOnEverySide) {
  auto const pose_at = [](int row, int col, Animation::GuardShieldFamily family) {
    return Animation::resolve_humanoid_guard_shield_pose({
        .has_left_hand_shield = true,
        .infantry_formation_unit = true,
        .formation_active = true,
        .defensive_layout_raised = true,
        .shield_family = family,
        .row = row,
        .col = col,
        .rows = 4,
        .cols = 5,
    });
  };

  using Pose = Animation::ShieldFormationPose;
  auto const roman = Animation::GuardShieldFamily::Roman;
  EXPECT_EQ(pose_at(3, 2, roman), Pose::RomanFront);
  EXPECT_EQ(pose_at(1, 2, roman), Pose::RomanTop);
  EXPECT_EQ(pose_at(1, 0, roman), Pose::RomanLeft);
  EXPECT_EQ(pose_at(1, 4, roman), Pose::RomanRight);
  EXPECT_EQ(pose_at(0, 2, roman), Pose::RomanRear);

  auto const carthage = Animation::GuardShieldFamily::Carthage;
  EXPECT_EQ(pose_at(3, 2, carthage), Pose::CarthageFront);
  EXPECT_EQ(pose_at(1, 0, carthage), Pose::CarthageLeft);
  EXPECT_EQ(pose_at(1, 4, carthage), Pose::CarthageRight);
  EXPECT_EQ(pose_at(1, 2, carthage), Pose::CarthageFront)
      << "a shield wall has no roof; interior men keep facing forward";
  EXPECT_EQ(pose_at(0, 2, carthage), Pose::CarthageFront)
      << "a shield wall does not cover its own back";
}

TEST(AnimationCoreGuardManifest, TheShieldWallTurnsBothWristsOutward) {
  using Pose = Animation::ShieldFormationPose;
  auto const guard = [](Pose pose) {
    return Animation::resolve_humanoid_guard_stance_pose(
        {.pose = pose, .amount = 1.0F, .shoulder_y = 1.4F});
  };
  auto const left = guard(Pose::CarthageLeft);
  auto const right = guard(Pose::CarthageRight);
  ASSERT_TRUE(left.turns_shield);
  ASSERT_TRUE(right.turns_shield);
  EXPECT_GT(left.shield_right.z, 0.7F);
  EXPECT_LT(right.shield_right.z, -0.7F);
  EXPECT_FLOAT_EQ(left.shield_right.x, right.shield_right.x);
  EXPECT_FLOAT_EQ(left.shield_up.y, 1.0F);
  EXPECT_FLOAT_EQ(right.shield_up.y, 1.0F);
}

TEST(HumanoidPrepare, RomanFormationFrontShieldMatchesDefaultRomanGuardFallback) {
  constexpr std::uint8_t k_base_role = 6;
  std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{
      Render::GL::roman_scutum_make_static_attachment(k_base_role),
  };
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const base_archetype = registry.register_unit_archetype(
      "tests/roman_formation_guard_face",
      Render::Creature::Pipeline::CreatureKind::Humanoid,
      attachments);
  ASSERT_NE(base_archetype, Render::Creature::k_invalid_archetype);

  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/roman_formation_guard_face_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  auto build_guard_attachment =
      [&](bool formation_active) -> const Render::Creature::StaticAttachmentSpec* {
    FixedSpecRenderer const owner(base_archetype);
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.force_single_soldier = true;
    ctx.allow_template_cache = false;

    Engine::Core::StandaloneEntity entity_scratch(111 + (formation_active ? 1 : 0));
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    EXPECT_NE(unit, nullptr);
    if (unit == nullptr) {
      return nullptr;
    }
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    unit->nation_id = Game::Systems::NationID::RomanRepublic;
    if (formation_active) {
      auto* formation_mode =
          entity.add_component<Engine::Core::FormationModeComponent>();
      EXPECT_NE(formation_mode, nullptr);
      if (formation_mode == nullptr) {
        return nullptr;
      }
      formation_mode->active = true;
    }
    ctx.entity = &entity;

    Render::GL::AnimationInputs anim{};
    anim.is_guarding = true;
    anim.guard_pose_progress = 1.0F;

    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(0U), prep);
    if (prep.bodies.requests().empty()) {
      return nullptr;
    }

    auto const* desc = registry.get(prep.bodies.requests().front().archetype);
    if (desc == nullptr || desc->bake_attachment_count != 1U) {
      return nullptr;
    }
    return &desc->bake_attachments.front();
  };

  auto const* default_attachment = build_guard_attachment(false);
  auto const* formation_attachment = build_guard_attachment(true);
  ASSERT_NE(default_attachment, nullptr);
  ASSERT_NE(formation_attachment, nullptr);

  QVector3D const default_forward =
      default_attachment->local_offset.mapVector(QVector3D(0.0F, 0.0F, 1.0F))
          .normalized();
  QVector3D const formation_forward =
      formation_attachment->local_offset.mapVector(QVector3D(0.0F, 0.0F, 1.0F))
          .normalized();
  EXPECT_GT(QVector3D::dotProduct(default_forward, formation_forward), 0.95F);
}

TEST(HumanoidPrepare, CarthageFormationFrontShieldTiltsOverBody) {
  constexpr std::uint8_t k_base_role = 6;
  std::array<Render::Creature::StaticAttachmentSpec, 1> attachments{
      Render::GL::carthage_shield_make_static_attachment({}, k_base_role),
  };
  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const base_archetype = registry.register_unit_archetype(
      "tests/carthage_formation_guard_tilt",
      Render::Creature::Pipeline::CreatureKind::Humanoid,
      attachments);
  ASSERT_NE(base_archetype, Render::Creature::k_invalid_archetype);

  class FixedSpecRenderer : public Render::GL::HumanoidRendererBase {
  public:
    explicit FixedSpecRenderer(Render::Creature::ArchetypeId archetype)
        : Render::GL::HumanoidRendererBase(make_spec(archetype)) {}

    static auto make_spec(Render::Creature::ArchetypeId archetype)
        -> Render::Creature::Pipeline::UnitVisualSpec {
      Render::Creature::Pipeline::UnitVisualSpec spec{};
      spec.debug_name = "tests/carthage_formation_guard_tilt_renderer";
      spec.kind = Render::Creature::Pipeline::CreatureKind::Humanoid;
      spec.archetype_id = archetype;
      spec.skip_default_facial_hair_archetype = true;
      return spec;
    }
  };

  auto build_front_attachment =
      [&](bool formation_active) -> const Render::Creature::StaticAttachmentSpec* {
    FixedSpecRenderer const owner(base_archetype);
    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.force_single_soldier = true;
    ctx.allow_template_cache = false;

    Engine::Core::StandaloneEntity entity_scratch(121 + (formation_active ? 1 : 0));
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
    EXPECT_NE(unit, nullptr);
    if (unit == nullptr) {
      return nullptr;
    }
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    unit->nation_id = Game::Systems::NationID::Carthage;
    if (formation_active) {
      auto* formation_mode =
          entity.add_component<Engine::Core::FormationModeComponent>();
      EXPECT_NE(formation_mode, nullptr);
      if (formation_mode == nullptr) {
        return nullptr;
      }
      formation_mode->active = true;
    }
    ctx.entity = &entity;

    Render::GL::AnimationInputs anim{};
    anim.is_guarding = true;
    anim.guard_pose_progress = 1.0F;

    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(0U), prep);
    if (prep.bodies.requests().empty()) {
      return nullptr;
    }

    auto const* desc = registry.get(prep.bodies.requests().front().archetype);
    if (desc == nullptr || desc->bake_attachment_count != 1U) {
      return nullptr;
    }
    return &desc->bake_attachments.front();
  };

  auto const* default_attachment = build_front_attachment(false);
  auto const* formation_attachment = build_front_attachment(true);
  ASSERT_NE(default_attachment, nullptr);
  ASSERT_NE(formation_attachment, nullptr);

  QVector3D const default_up =
      default_attachment->local_offset.mapVector(QVector3D(0.0F, 1.0F, 0.0F))
          .normalized();
  QVector3D const formation_up =
      formation_attachment->local_offset.mapVector(QVector3D(0.0F, 1.0F, 0.0F))
          .normalized();
  EXPECT_LT(default_up.z(), -0.15F);
  EXPECT_LT(formation_up.z(), -0.15F);
}

TEST(HumanoidPrepare, AmbientIdleContextSelectsCorrectIdleClipVariant) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;
  using Render::GL::AmbientIdleType;

  auto const archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  Render::GL::HumanoidAnimationContext idle_no_ambient{};
  idle_no_ambient.ambient_idle_type = AmbientIdleType::None;
  auto const no_ambient = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, idle_no_ambient);
  ASSERT_TRUE(no_ambient.has_value());
  EXPECT_EQ(no_ambient->clip_id, Render::Creature::k_humanoid_idle_clip);

  Render::GL::HumanoidAnimationContext idle_squat{};
  idle_squat.ambient_idle_type = AmbientIdleType::SitDown;
  idle_squat.ambient_idle_phase = 0.5F;
  auto const squat = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, idle_squat);
  ASSERT_TRUE(squat.has_value());
  EXPECT_EQ(squat->clip_id, Render::Creature::k_humanoid_idle_squat_clip);

  Render::GL::HumanoidAnimationContext idle_jump{};
  idle_jump.ambient_idle_type = AmbientIdleType::Jump;
  idle_jump.ambient_idle_phase = 0.5F;
  auto const jump = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, idle_jump);
  ASSERT_TRUE(jump.has_value());
  EXPECT_EQ(jump->clip_id, Render::Creature::k_humanoid_idle_jump_clip);

  Render::GL::HumanoidAnimationContext idle_weapon{};
  idle_weapon.ambient_idle_type = AmbientIdleType::RaiseWeapon;
  idle_weapon.ambient_idle_phase = 0.5F;
  auto const weapon = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, idle_weapon);
  ASSERT_TRUE(weapon.has_value());
  EXPECT_EQ(weapon->clip_id, Render::Creature::k_humanoid_idle_weapon_clip);

  Render::GL::HumanoidAnimationContext idle_weave{};
  idle_weave.ambient_idle_type = AmbientIdleType::ShiftWeight;
  idle_weave.ambient_idle_phase = 0.5F;
  auto const weave = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, idle_weave);
  ASSERT_TRUE(weave.has_value());
  EXPECT_EQ(weave->clip_id, Render::Creature::k_humanoid_idle_weave_clip);
}

TEST(HumanoidPrepare, RomanSwordsmanUsesRomanScutumRoleLayout) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/roman/swordsman");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto const archetype_id = find_archetype_id("troops/roman/swordsman");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(extra_role_color_count(archetype_id),
            Render::GL::k_historical_helmet_role_count +
                Render::GL::k_roman_greaves_role_count +
                Render::GL::k_roman_shoulder_cover_role_count +
                Render::GL::k_roman_scutum_role_count +
                Render::GL::k_roman_light_armor_role_count +
                Render::GL::k_sword_role_count + Render::GL::k_scabbard_role_count);
}

TEST(HumanoidPrepare, BuiltInRomanSwordsmanRemainsVisibleAfterGuardTransition) {
  Render::GL::reset_humanoid_runtime_context();

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/roman/swordsman");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;

  Engine::Core::StandaloneEntity entity_scratch(91);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* persistent =
      entity.add_component<Render::Creature::HumanoidAnimationStateComponent>();
  auto* formation_mode = entity.add_component<Engine::Core::FormationModeComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(persistent, nullptr);
  ASSERT_NE(formation_mode, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  formation_mode->active = true;
  ctx.entity = &entity;

  auto expect_visible = [&](float animation_time) {
    ctx.animation_time = animation_time;
    CountingSubmitter sink;
    renderer(ctx, sink);
    ASSERT_EQ(sink.rigged_calls, 1);
    EXPECT_EQ(sink.dressed_calls, 1);
    ASSERT_EQ(sink.rigged_mesh_min_world_y.size(), 1U);
    EXPECT_TRUE(std::isfinite(sink.rigged_mesh_min_world_y.front()));
  };

  expect_visible(1.0F);
  expect_visible(1.75F);
  expect_visible(3.25F);
}

TEST(HumanoidPrepare, RomanArcherUsesRomanCloakRoleLayout) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/roman/archer");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Archer;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto const archetype_id = find_archetype_id("troops/roman/archer");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(extra_role_color_count(archetype_id),
            Render::GL::k_roman_light_helmet_role_count +
                Render::GL::k_roman_greaves_role_count +
                Render::GL::k_quiver_role_count +
                Render::GL::k_roman_light_armor_role_count +
                Render::GL::k_bow_role_count + Render::GL::k_cloak_role_count);
}

TEST(HumanoidPrepare, RomanSpearmanUsesGreavesAndShoulderRoleLayout) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/roman/spearman");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto const archetype_id = find_archetype_id("troops/roman/spearman");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(extra_role_color_count(archetype_id),
            Render::GL::k_roman_heavy_helmet_role_count +
                Render::GL::k_roman_greaves_role_count +
                Render::GL::k_roman_shoulder_cover_role_count +
                Render::GL::k_roman_light_armor_role_count +
                Render::GL::k_spear_role_count);
}

TEST(HumanoidPrepare, CarthageSwordsmanUsesCarthageShieldRoleLayout) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/carthage/swordsman");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::Carthage;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto const archetype_id = find_archetype_id("troops/carthage/swordsman");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(extra_role_color_count(archetype_id),
            Render::GL::k_carthage_heavy_helmet_role_count +
                Render::GL::k_carthage_shield_role_count +
                Render::GL::k_carthage_shoulder_cover_role_count +
                Render::GL::k_armor_heavy_carthage_role_count +
                Render::GL::k_sword_role_count + Render::GL::k_scabbard_role_count);
}

TEST(HumanoidPrepare, RomanHealerUsesSenatorRobeRoleLayout) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/roman/healer");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Healer;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto const archetype_id = find_archetype_id("troops/roman/healer");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  EXPECT_EQ(extra_role_color_count(archetype_id), k_roman_senator_role_count);
}

TEST(HumanoidPrepare, CarthageHealerUsesDarkMageRobeRoleLayout) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/carthage/healer");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Healer;
  unit->nation_id = Game::Systems::NationID::Carthage;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto const archetype_id = find_archetype_id("troops/carthage/healer");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  EXPECT_EQ(extra_role_color_count(archetype_id), k_carthage_dark_mage_role_count);
}

TEST(HumanoidPrepare, RomanBuilderUsesSupportLoadoutRoleLayout) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/roman/builder");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto const archetype_id = find_archetype_id("troops/roman/builder");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(extra_role_color_count(archetype_id),
            k_roman_builder_tunic_role_count + Render::GL::k_straw_hat_role_count +
                Render::GL::k_tool_belt_role_count +
                Render::GL::k_work_apron_role_count +
                Render::GL::k_arm_guards_role_count);
}

TEST(HumanoidPrepare, CarthageBuilderUsesSupportLoadoutRoleLayout) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/carthage/builder");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->nation_id = Game::Systems::NationID::Carthage;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto const archetype_id = find_archetype_id("troops/carthage/builder");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(
      extra_role_color_count(archetype_id),
      Render::GL::k_craftsman_cap_role_count + k_carthage_builder_robes_role_count +
          Render::GL::k_tool_belt_role_count + Render::GL::k_work_apron_role_count +
          Render::GL::k_arm_guards_role_count);
}

TEST(HumanoidPrepare, RomanCivilianUsesDataLoadoutRoleLayout) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/roman/civilian");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Civilian;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto const archetype_id = find_archetype_id("troops/roman/civilian");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(extra_role_color_count(archetype_id),
            k_roman_builder_tunic_role_count + k_roman_civilian_mantle_role_count +
                k_civilian_pack_role_count);
}

TEST(HumanoidPrepare, CarthageCivilianUsesDataLoadoutRoleLayout) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/carthage/civilian");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Civilian;
  unit->nation_id = Game::Systems::NationID::Carthage;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto const archetype_id = find_archetype_id("troops/carthage/civilian");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(extra_role_color_count(archetype_id),
            k_carthage_builder_headwrap_role_count +
                k_carthage_builder_robes_role_count +
                k_carthage_civilian_sash_role_count + k_civilian_pack_role_count);
}

TEST(HumanoidPrepare, RomanCivilianGarmentsUseCompactAttachmentCount) {
  EXPECT_LE(render_runtime_mesh_count("troops/roman/civilian",
                                      Game::Units::SpawnType::Civilian,
                                      Game::Systems::NationID::RomanRepublic,
                                      false),
            16);
}

TEST(HumanoidPrepare, CarthageCivilianGarmentsUseCompactAttachmentCount) {
  EXPECT_LE(render_runtime_mesh_count("troops/carthage/civilian",
                                      Game::Units::SpawnType::Civilian,
                                      Game::Systems::NationID::Carthage,
                                      false),
            16);
}

TEST(HumanoidPrepare, RomanMountedSwordsmanUsesRomanScutumRoleLayout) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/roman/horse_swordsman");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::MountedSwordsman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto const archetype_id = find_archetype_id("troops/roman/horse_swordsman/rider");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(extra_role_color_count(archetype_id),
            Render::GL::k_roman_heavy_helmet_role_count +
                Render::GL::k_roman_shoulder_cover_role_count +
                Render::GL::k_roman_scutum_role_count +
                Render::GL::k_roman_heavy_armor_role_count +
                Render::GL::k_sword_role_count + Render::GL::k_scabbard_role_count);
}

TEST(HumanoidPrepare, CarthageMountedSwordsmanUsesCarthageShieldRoleLayout) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get("troops/carthage/horse_swordsman");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::MountedSwordsman;
  unit->nation_id = Game::Systems::NationID::Carthage;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto const archetype_id = find_archetype_id("troops/carthage/horse_swordsman/rider");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(extra_role_color_count(archetype_id),
            Render::GL::k_carthage_heavy_helmet_role_count +
                Render::GL::k_carthage_shield_role_count +
                Render::GL::k_carthage_shoulder_cover_role_count +
                Render::GL::k_armor_heavy_carthage_role_count +
                Render::GL::k_sword_role_count + Render::GL::k_scabbard_role_count);
}

TEST(HumanoidPrepare, BowReadyRootRequestUsesSurfaceGroundingContract) {
  BowReadyRegressionRenderer const renderer;
  ScopedFlatTerrain const terrain(2.4F);

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Archer;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;

  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->position.x = 0.35F;
  transform->position.y = 6.0F;
  transform->position.z = -0.2F;
  transform->scale.x = 1.0F;
  transform->scale.y = 1.0F;
  transform->scale.z = 1.0F;

  ctx.entity = &entity;

  Render::GL::AnimationInputs const anim{};
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      renderer, ctx, anim, test_runtime(0U), prep);

  ASSERT_EQ(prep.bodies.requests().size(), 1U);
  EXPECT_FALSE(prep.bodies.requests().front().world_already_grounded);
}

TEST(HumanoidPrepare, BowReadySubmittedSurfaceGroundingTouchesTerrain) {
  BowReadyRegressionRenderer const renderer;
  ScopedFlatTerrain const terrain(2.4F);

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Archer;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;

  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->position.x = 0.35F;
  transform->position.y = 6.0F;
  transform->position.z = -0.2F;
  transform->scale.x = 1.0F;
  transform->scale.y = 1.0F;
  transform->scale.z = 1.0F;

  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer.render(ctx, sink);

  ASSERT_EQ(sink.rigged_calls, 1);
  ASSERT_EQ(sink.rigged_world_y.size(), 1U);
  EXPECT_NEAR(sink.rigged_world_y.front(), 2.4F, 0.1F);
}

TEST(HumanoidPrepare, CommanderJumpLiftSurvivesSurfaceGrounding) {
  ScopedFlatTerrain const terrain(1.5F);

  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;

  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->position.x = 0.1F;
  transform->position.y = 6.0F;
  transform->position.z = -0.2F;

  auto* commander = entity.add_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander, nullptr);
  commander->jump_active = true;
  commander->jump_height_offset = 0.35F;

  ctx.entity = &entity;

  Render::GL::AnimationInputs const anim{};
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(1U), prep);

  CountingSubmitter sink;
  Render::Creature::Pipeline::submit_preparation(prep, sink);

  ASSERT_EQ(sink.rigged_calls, 1);
  ASSERT_EQ(sink.rigged_world_y.size(), 1U);
  ASSERT_EQ(sink.rigged_mesh_min_world_y.size(), 1U);
  EXPECT_NEAR(sink.rigged_world_y.front(), 1.85F, 0.1F);
  EXPECT_GT(sink.rigged_mesh_min_world_y.front(), 1.55F);
}

TEST(HumanoidPrepare, RenderIndividualsOverrideLimitsPreparedSoldiers) {
  ScopedFlatTerrain const terrain(0.0F);

  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Archer;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->render_individuals_per_unit_override = 3;

  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->position.x = 0.0F;
  transform->position.y = 0.0F;
  transform->position.z = 0.0F;
  transform->scale.x = 1.0F;
  transform->scale.y = 1.0F;
  transform->scale.z = 1.0F;

  ctx.entity = &entity;

  Render::GL::AnimationInputs const anim{};
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  EXPECT_EQ(prep.bodies.requests().size(), 3U);
}

TEST(HumanoidPrepare, ActiveSoldierCasualtiesRenderDeathRequests) {
  ScopedFlatTerrain const terrain(0.0F);

  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(60, 100, 0.0F, 0.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Archer;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->render_individuals_per_unit_override = 3;

  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->position.x = 0.0F;
  transform->position.y = 0.0F;
  transform->position.z = 0.0F;
  transform->scale.x = 1.0F;
  transform->scale.y = 1.0F;
  transform->scale.z = 1.0F;

  auto* casualties =
      entity.add_component<Engine::Core::SoldierCasualtyAnimationComponent>();
  ASSERT_NE(casualties, nullptr);
  casualties->entries.push_back({
      .slot_index = 0U,
      .profile = Engine::Core::DeathSequenceProfile::Infantry,
      .state = Engine::Core::DeathSequenceState::Dying,
      .state_time = 0.2F,
      .state_duration = 1.0F,
      .dead_hold_duration = 0.8F,
      .sequence_variant = 0U,
  });

  ctx.entity = &entity;

  Render::GL::AnimationInputs const anim{};
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  ASSERT_EQ(prep.bodies.requests().size(), 3U);
  EXPECT_EQ(std::count_if(prep.bodies.requests().begin(),
                          prep.bodies.requests().end(),
                          [](const auto& req) {
                            return req.state == Render::Creature::AnimationStateId::Die;
                          }),
            1);
}

TEST(HumanoidPrepare, LaunchedChargeCasualtyTravelsAndTumblesInSubmittedWorld) {
  ScopedFlatTerrain const terrain(0.0F);

  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  auto casualty_origin = [&owner, &ctx](bool launched) {
    Engine::Core::StandaloneEntity entity_scratch(1);
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit = entity.add_component<Engine::Core::UnitComponent>(75, 100, 0.0F, 0.0F);
    unit->spawn_type = Game::Units::SpawnType::Spearman;
    unit->nation_id = Game::Systems::NationID::Carthage;
    unit->render_individuals_per_unit_override = 4;

    auto* transform = entity.add_component<Engine::Core::TransformComponent>();
    transform->scale = {1.0F, 1.0F, 1.0F};

    auto* casualties =
        entity.add_component<Engine::Core::SoldierCasualtyAnimationComponent>();
    casualties->entries.push_back({
        .slot_index = 0U,
        .profile = Engine::Core::DeathSequenceProfile::Infantry,
        .state = Engine::Core::DeathSequenceState::Dying,
        .state_time = 0.45F,
        .state_duration = 1.0F,
        .dead_hold_duration = 0.8F,
        .sequence_variant = 0U,
        .launched = launched,
        .launch_velocity_x = launched ? 7.0F : 0.0F,
        .launch_velocity_y = launched ? 8.0F : 0.0F,
        .launch_velocity_z = launched ? 2.0F : 0.0F,
        .launch_pitch_speed = launched ? 250.0F : 0.0F,
        .launch_roll_speed = launched ? -110.0F : 0.0F,
    });
    ctx.entity = &entity;

    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, Render::GL::AnimationInputs{}, test_runtime(0U), prep);

    auto const casualty =
        std::find_if(prep.bodies.requests().begin(),
                     prep.bodies.requests().end(),
                     [](auto const& request) { return request.instance_index == 0U; });
    EXPECT_NE(casualty, prep.bodies.requests().end());
    return std::make_pair(casualty->world.map(QVector3D{}),
                          casualty->world.mapVector(QVector3D(0.0F, 1.0F, 0.0F)));
  };

  auto const [resting_origin, resting_up] = casualty_origin(false);
  auto const [launched_origin, launched_up] = casualty_origin(true);

  float const travelled = std::hypot(launched_origin.x() - resting_origin.x(),
                                     launched_origin.z() - resting_origin.z());
  EXPECT_GT(travelled, 0.75F);
  EXPECT_GT(launched_origin.y(), 1.0F);
  EXPECT_LT(
      std::abs(QVector3D::dotProduct(launched_up.normalized(), QVector3D(0, 1, 0))),
      0.8F);
}

TEST(HumanoidPrepare, BowReadySubmittedVisibleGeometryTouchesTerrain) {
  BowReadyRegressionRenderer const renderer;
  ScopedFlatTerrain const terrain(2.4F);

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Archer;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;

  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->position.x = 0.35F;
  transform->position.y = 6.0F;
  transform->position.z = -0.2F;
  transform->scale.x = 1.0F;
  transform->scale.y = 1.0F;
  transform->scale.z = 1.0F;

  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer.render(ctx, sink);

  ASSERT_EQ(sink.rigged_calls, 1);
  ASSERT_EQ(sink.rigged_world_y.size(), 1U);
  EXPECT_NEAR(sink.rigged_world_y.front(), 2.4F, 0.1F);
}

TEST(HumanoidPrepare, BuiltInArchersUseSurfaceGroundingInIdlePose) {
  ScopedFlatTerrain const terrain(2.4F);
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);

  auto verify_archer = [&](const char* renderer_id, Game::Systems::NationID nation_id) {
    const auto renderer = registry.get(renderer_id);
    ASSERT_TRUE(static_cast<bool>(renderer));

    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.force_single_soldier = true;
    ctx.allow_template_cache = false;

    Engine::Core::StandaloneEntity entity_scratch(1);
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
    ASSERT_NE(unit, nullptr);
    unit->spawn_type = Game::Units::SpawnType::Archer;
    unit->nation_id = nation_id;

    auto* transform = entity.add_component<Engine::Core::TransformComponent>();
    ASSERT_NE(transform, nullptr);
    transform->position.x = 0.35F;
    transform->position.y = 6.0F;
    transform->position.z = -0.2F;
    transform->scale.x = 1.0F;
    transform->scale.y = 1.0F;
    transform->scale.z = 1.0F;

    ctx.entity = &entity;

    CountingSubmitter sink;
    renderer(ctx, sink);

    ASSERT_EQ(sink.rigged_calls, 1);
    EXPECT_EQ(sink.dressed_calls, 1);
    ASSERT_EQ(sink.rigged_world_y.size(), 1U);
    EXPECT_NEAR(sink.rigged_world_y.front(), 2.4F, 0.1F);
  };

  verify_archer("troops/roman/archer", Game::Systems::NationID::RomanRepublic);
  verify_archer("troops/carthage/archer", Game::Systems::NationID::Carthage);
}

TEST(HumanoidPrepare, BuiltInArchersVisibleIdleGeometryTouchesTerrain) {
  ScopedFlatTerrain const terrain(2.4F);
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);

  auto verify_archer = [&](const char* renderer_id, Game::Systems::NationID nation_id) {
    const auto renderer = registry.get(renderer_id);
    ASSERT_TRUE(static_cast<bool>(renderer));

    Render::GL::DrawContext ctx{};
    ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
    ctx.force_single_soldier = true;
    ctx.allow_template_cache = false;

    Engine::Core::StandaloneEntity entity_scratch(1);
    Engine::Core::Entity& entity = entity_scratch.entity();
    auto* unit =
        entity.add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
    ASSERT_NE(unit, nullptr);
    unit->spawn_type = Game::Units::SpawnType::Archer;
    unit->nation_id = nation_id;

    auto* transform = entity.add_component<Engine::Core::TransformComponent>();
    ASSERT_NE(transform, nullptr);
    transform->position.x = 0.35F;
    transform->position.y = 6.0F;
    transform->position.z = -0.2F;
    transform->scale.x = 1.0F;
    transform->scale.y = 1.0F;
    transform->scale.z = 1.0F;

    ctx.entity = &entity;

    CountingSubmitter sink;
    renderer(ctx, sink);

    ASSERT_EQ(sink.rigged_calls, 1);
    EXPECT_EQ(sink.dressed_calls, 1);
    ASSERT_EQ(sink.rigged_world_y.size(), 1U);
    EXPECT_NEAR(sink.rigged_world_y.front(), 2.4F, 0.1F);
  };

  verify_archer("troops/roman/archer", Game::Systems::NationID::RomanRepublic);
  verify_archer("troops/carthage/archer", Game::Systems::NationID::Carthage);
}

TEST(HumanoidPrepare, MixedBatchOnlySubmitsMainRows) {
  using namespace Render::Creature::Pipeline;

  CountingSubmitter sink;
  CreaturePreparationResult prep;
  for (int i = 0; i < 5; ++i) {
    Render::Creature::CreatureRenderRequest req{};
    req.archetype = Render::Creature::ArchetypeRegistry::k_humanoid_base;
    req.state = Render::Creature::AnimationStateId::Idle;
    req.lod = Render::Creature::CreatureLOD::Full;
    req.pass = (i % 2 == 0) ? RenderPassIntent::Main : RenderPassIntent::Shadow;
    req.seed = static_cast<std::uint32_t>(i + 1);
    req.world_already_grounded = true;
    prep.bodies.add_request(req);
  }
  const auto stats = submit_preparation(prep, sink);

  EXPECT_EQ(stats.entities_submitted, 3U);
}

TEST(HumanoidPrepare, DeriveUnitSeedHonorsOverride) {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.has_seed_override = true;
  ctx.seed_override = 0xDEADBEEFU;
  EXPECT_EQ(Render::Creature::Pipeline::derive_unit_seed(ctx, nullptr), 0xDEADBEEFU);
}

TEST(HumanoidPrepare, DeriveUnitSeedDeterministicWithoutOverride) {
  Render::GL::DrawContext const ctx{};

  EXPECT_EQ(Render::Creature::Pipeline::derive_unit_seed(ctx, nullptr), 0U);
}

TEST(HumanoidPrepare, BuildSoldierLayoutIsDeterministic) {
  Render::Entity::FormationInstanceRequest inputs{};
  inputs.unit_layout = Game::Formation::UnitLayoutLibrary::instance().resolve(
      "rome", "close_order_infantry");
  inputs.idx = 3;
  inputs.row = 1;
  inputs.col = 1;
  inputs.rows = 2;
  inputs.cols = 2;
  inputs.formation_spacing = 1.25F;
  inputs.seed = 0x12345678U;
  inputs.force_single_soldier = false;
  inputs.melee_attack = true;
  inputs.animation_time = 2.5F;

  inputs.soldier_offsets = &Game::Formation::UnitLayoutSystem::instance();

  auto const first = Render::Entity::build_formation_instance(inputs);
  auto const second = Render::Entity::build_formation_instance(inputs);

  EXPECT_FLOAT_EQ(first.offset_x, second.offset_x);
  EXPECT_FLOAT_EQ(first.offset_z, second.offset_z);
  EXPECT_FLOAT_EQ(first.vertical_jitter, second.vertical_jitter);
  EXPECT_FLOAT_EQ(first.yaw_offset, second.yaw_offset);
  EXPECT_FLOAT_EQ(first.individuality.gait_phase_offset,
                  second.individuality.gait_phase_offset);
  EXPECT_EQ(first.inst_seed, second.inst_seed);
}

TEST(HumanoidPrepare, BuildSoldierLayoutLeavesSingleSoldierUnjittered) {
  Render::Entity::FormationInstanceRequest inputs{};
  inputs.unit_layout = Game::Formation::UnitLayoutLibrary::instance().resolve(
      "rome", "close_order_infantry");
  inputs.idx = 0;
  inputs.row = 0;
  inputs.col = 0;
  inputs.rows = 1;
  inputs.cols = 1;
  inputs.formation_spacing = 1.0F;
  inputs.seed = 0xCAFEBABEU;
  inputs.force_single_soldier = true;
  inputs.melee_attack = false;
  inputs.animation_time = 0.0F;

  auto const layout = Render::Entity::build_formation_instance(inputs);

  EXPECT_FLOAT_EQ(layout.offset_x, 0.0F);
  EXPECT_FLOAT_EQ(layout.offset_z, 0.0F);
  EXPECT_FLOAT_EQ(layout.vertical_jitter, 0.0F);
  EXPECT_FLOAT_EQ(layout.yaw_offset, 0.0F);
  EXPECT_FLOAT_EQ(layout.individuality.gait_phase_offset, 0.0F);
  EXPECT_EQ(layout.inst_seed, inputs.seed);
}

TEST(HumanoidPrepare, CavalryWedgeNarrowsTowardTheFrontRank) {
  auto const layout =
      Game::Formation::UnitLayoutLibrary::instance().resolve("rome", "cavalry_wedge");
  ASSERT_NE(layout, Game::Formation::k_invalid_layout);

  float const spacing = Render::GL::cavalry_formation_spacing(0.95F);
  auto const riders = Game::Formation::UnitLayoutSystem::instance().compute(
      layout, 9, 3, spacing, 0x12345678U);
  ASSERT_EQ(riders.size(), 9U);

  auto rank_extent = [&riders](std::size_t first, std::size_t last) {
    float widest = 0.0F;
    for (std::size_t i = first; i <= last; ++i) {
      widest = std::max(widest, std::abs(riders[i].offset_x));
    }
    return widest;
  };
  auto rank_depth = [&riders](std::size_t first, std::size_t last) {
    float sum = 0.0F;
    for (std::size_t i = first; i <= last; ++i) {
      sum += riders[i].offset_z;
    }
    return sum / static_cast<float>(last - first + 1U);
  };

  EXPECT_GT(rank_depth(0, 0) - rank_depth(1, 3), spacing * 0.5F);
  EXPECT_GT(rank_depth(1, 3) - rank_depth(4, 8), spacing * 0.5F);
  EXPECT_LT(rank_extent(0, 0), rank_extent(1, 3));
  EXPECT_LT(rank_extent(1, 3), rank_extent(4, 8));
}

TEST(HumanoidPrepare, BuildLocomotionStateIsDeterministicForRun) {
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.anim.time = 1.5F;
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Run;
  inputs.variation.walk_speed_mult = 1.10F;
  inputs.move_speed = 4.8F;
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.movement_target = QVector3D(3.0F, 0.0F, 8.0F);
  inputs.has_movement_target = true;
  inputs.animation_time = 1.5F;
  inputs.individuality.gait_phase_offset = 0.125F;

  auto const first = Render::Humanoid::build_humanoid_locomotion_state(inputs);
  auto const second = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  EXPECT_EQ(first.gait.state, Render::GL::HumanoidMotionState::Run);
  EXPECT_EQ(first.gait.state, second.gait.state);
  EXPECT_FLOAT_EQ(first.gait.cycle_time, second.gait.cycle_time);
  EXPECT_FLOAT_EQ(first.gait.cycle_phase, second.gait.cycle_phase);
  EXPECT_FLOAT_EQ(first.gait.normalized_speed, second.gait.normalized_speed);
  EXPECT_FLOAT_EQ(first.gait.stride_distance, second.gait.stride_distance);
  EXPECT_EQ(first.has_movement_target, second.has_movement_target);
  EXPECT_GT(first.gait.cycle_time, 0.0F);
  EXPECT_GT(first.gait.stride_distance, 0.0F);
}

TEST(HumanoidPrepare, BuildLocomotionStateUsesAuthoritativeMovementState) {
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.variation.walk_speed_mult = 1.0F;
  inputs.entity_forward = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.animation_time = 1.0F;
  inputs.individuality.gait_phase_offset = 0.0F;

  inputs.move_speed = 2.30F;
  auto const walking = Render::Humanoid::build_humanoid_locomotion_state(inputs);
  EXPECT_EQ(walking.gait.state, Render::GL::HumanoidMotionState::Walk);

  inputs.move_speed = 3.30F;
  auto const speed_only = Render::Humanoid::build_humanoid_locomotion_state(inputs);
  EXPECT_EQ(speed_only.gait.state, Render::GL::HumanoidMotionState::Walk);

  inputs.move_speed = 1.20F;
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Run;
  auto const state_promoted = Render::Humanoid::build_humanoid_locomotion_state(inputs);
  EXPECT_EQ(state_promoted.gait.state, Render::GL::HumanoidMotionState::Run);
}

TEST(HumanoidPrepare, BuildLocomotionStateWalkCadenceTightensAsSpeedRises) {
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.variation.walk_speed_mult = 1.0F;
  inputs.entity_forward = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.animation_time = 1.0F;
  inputs.individuality.gait_phase_offset = 0.0F;

  inputs.move_speed = 1.25F;
  auto const slow_walk = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  inputs.move_speed = 2.35F;
  auto const brisk_walk = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  EXPECT_GT(slow_walk.gait.cycle_time, brisk_walk.gait.cycle_time);
  EXPECT_LT(slow_walk.gait.stride_distance, brisk_walk.gait.stride_distance);
}

TEST(HumanoidPrepare, BuildLocomotionStateAnimatesIdlePhaseOverTime) {
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Idle;
  inputs.variation.walk_speed_mult = 1.0F;
  inputs.animation_time = 0.10F;
  inputs.individuality.gait_phase_offset = 0.125F;

  auto const first = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  inputs.animation_time = 0.90F;
  auto const second = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  EXPECT_FLOAT_EQ(first.gait.cycle_time, 1.6F);
  EXPECT_LT(first.gait.cycle_phase, second.gait.cycle_phase);
  EXPECT_NEAR(first.gait.cycle_phase, 0.140625F, 1.0e-6F);
  EXPECT_NEAR(second.gait.cycle_phase, 0.640625F, 1.0e-6F);
  EXPECT_FLOAT_EQ(first.gait.stride_distance, 0.0F);
  EXPECT_FLOAT_EQ(second.gait.stride_distance, 0.0F);
}

TEST(HumanoidPrepare, BuildLocomotionStateKeepsAdvancingPhaseDuringCadenceChanges) {
  auto wrapped_forward_delta = [](float start, float end) {
    float delta = end - start;
    if (delta < 0.0F) {
      delta += 1.0F;
    }
    return delta;
  };

  Render::Creature::HumanoidAnimationStateComponent persistent{};
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.variation.walk_speed_mult = 1.0F;
  inputs.entity_forward = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.individuality.gait_phase_offset = 0.125F;
  inputs.persistent_state = &persistent;
  inputs.allow_persistent_update = true;
  inputs.animation_time = 1.00F;
  inputs.move_speed = 1.25F;

  auto const first = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  inputs.animation_time += 1.0F / 60.0F;
  inputs.move_speed = 2.35F;
  auto const second = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  EXPECT_GT(wrapped_forward_delta(first.gait.cycle_phase, second.gait.cycle_phase),
            0.01F);
  EXPECT_LT(second.gait.cycle_time, first.gait.cycle_time);
}

TEST(HumanoidPrepare, BuildLocomotionStatePreservesPhaseAcrossWalkRunTransition) {
  auto wrapped_phase_delta = [](float a, float b) {
    float const direct = std::abs(a - b);
    return std::min(direct, 1.0F - direct);
  };

  Render::Creature::HumanoidAnimationStateComponent persistent{};
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.variation.walk_speed_mult = 1.0F;
  inputs.entity_forward = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.individuality.gait_phase_offset = 0.125F;
  inputs.persistent_state = &persistent;
  inputs.allow_persistent_update = true;

  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.animation_time = 1.50F;
  inputs.move_speed = 2.30F;
  auto const walking = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Run;
  inputs.animation_time += 1.0F / 60.0F;
  inputs.move_speed = 5.10F;
  auto const running = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  EXPECT_EQ(walking.gait.state, Render::GL::HumanoidMotionState::Walk);
  EXPECT_EQ(running.gait.state, Render::GL::HumanoidMotionState::Run);
  EXPECT_LT(wrapped_phase_delta(walking.gait.cycle_phase, running.gait.cycle_phase),
            0.08F);
  EXPECT_GT(running.gait.run_blend, 0.0F);
}

TEST(HumanoidPrepare, BuildLocomotionStateSkipsPersistentWritesWhenUpdatesDisabled) {
  Render::Creature::HumanoidAnimationStateComponent persistent{};
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.variation.walk_speed_mult = 1.0F;
  inputs.entity_forward = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.individuality.gait_phase_offset = 0.125F;
  inputs.persistent_state = &persistent;
  inputs.allow_persistent_update = true;
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.animation_time = 0.75F;
  inputs.move_speed = 2.30F;
  auto const seeded = Render::Humanoid::build_humanoid_locomotion_state(inputs);
  ASSERT_EQ(seeded.gait.state, Render::GL::HumanoidMotionState::Walk);

  auto const snapshot = persistent;

  inputs.allow_persistent_update = false;
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Run;
  inputs.animation_time += 1.0F / 60.0F;
  inputs.move_speed = 5.10F;
  auto const preview = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  EXPECT_FLOAT_EQ(persistent.locomotion.phase, snapshot.locomotion.phase);
  EXPECT_FLOAT_EQ(persistent.locomotion.filtered_speed,
                  snapshot.locomotion.filtered_speed);
  EXPECT_FLOAT_EQ(persistent.locomotion.run_blend, snapshot.locomotion.run_blend);
  EXPECT_EQ(persistent.locomotion.state, snapshot.locomotion.state);
  EXPECT_GT(preview.gait.run_blend, snapshot.locomotion.run_blend);
}

TEST(HumanoidPrepare, TemplatePrewarmSamplingLeavesPersistentAnimationStateUntouched) {
  Engine::Core::StandaloneEntity entity_scratch(7);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* humanoid_state =
      entity.add_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(humanoid_state, nullptr);
  humanoid_state->initialized = true;
  humanoid_state->idle_duration = 2.0F;
  humanoid_state->last_sample_time = 4.0F;
  humanoid_state->locomotion.initialized = true;
  humanoid_state->locomotion.phase = 0.35F;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &entity;
  ctx.animation_time = 6.0F;
  ctx.template_prewarm = true;

  auto const anim = Render::GL::sample_anim_state(ctx);

  EXPECT_FLOAT_EQ(anim.idle_duration, 4.0F);
  EXPECT_FLOAT_EQ(humanoid_state->idle_duration, 2.0F);
  EXPECT_FLOAT_EQ(humanoid_state->last_sample_time, 4.0F);
  EXPECT_FLOAT_EQ(humanoid_state->locomotion.phase, 0.35F);
}

TEST(HumanoidPrepare, LocomotionBlendSoftensEarlyStrideAmplitude) {
  Render::GL::VariationParams const variation =
      Render::GL::VariationParams::from_seed(12345U);

  Render::GL::HumanoidGaitDescriptor eased{};
  eased.state = Render::GL::HumanoidMotionState::Walk;
  eased.normalized_speed = 1.0F;
  eased.cycle_time = 0.92F / std::max(0.1F, variation.walk_speed_mult);
  eased.cycle_phase = 0.25F;
  eased.locomotion_blend = 0.20F;

  auto full = eased;
  full.locomotion_blend = 1.0F;

  Render::GL::HumanoidPose eased_pose{};
  Render::GL::HumanoidPose full_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      12345U, 0.25F, eased, variation, eased_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      12345U, 0.25F, full, variation, full_pose);

  float const eased_stride = std::abs(eased_pose.foot_l.z() - eased_pose.foot_r.z());
  float const full_stride = std::abs(full_pose.foot_l.z() - full_pose.foot_r.z());
  EXPECT_GT(full_stride, eased_stride + 0.015F);
}

TEST(HumanoidPrepare, WalkPoseTransfersMoreWeightThanRun) {
  Render::GL::VariationParams const variation =
      Render::GL::VariationParams::from_seed(4242U);

  Render::GL::HumanoidGaitDescriptor walk{};
  walk.state = Render::GL::HumanoidMotionState::Walk;
  walk.normalized_speed = 1.0F;
  walk.cycle_time = 0.90F / std::max(0.1F, variation.walk_speed_mult);
  walk.cycle_phase = 0.12F;
  walk.locomotion_blend = 1.0F;
  walk.stride_distance = 2.35F * walk.cycle_time;

  auto run = walk;
  run.state = Render::GL::HumanoidMotionState::Run;
  run.run_blend = 1.0F;
  run.cycle_time = 0.52F / std::max(0.1F, variation.walk_speed_mult);
  run.stride_distance = 5.10F * run.cycle_time;

  Render::GL::HumanoidPose walk_pose{};
  Render::GL::HumanoidPose run_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      4242U, 0.12F, walk, variation, walk_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      4242U, 0.12F, run, variation, run_pose);

  EXPECT_GT(std::abs(walk_pose.pelvis_pos.x()),
            std::abs(run_pose.pelvis_pos.x()) + 0.004F);
}

TEST(HumanoidPrepare, TurnSignalIntroducesUpperBodyTwistDuringLocomotion) {
  Render::GL::VariationParams const variation =
      Render::GL::VariationParams::from_seed(777U);

  Render::GL::HumanoidGaitDescriptor neutral{};
  neutral.state = Render::GL::HumanoidMotionState::Walk;
  neutral.normalized_speed = 1.0F;
  neutral.cycle_time = 0.92F / std::max(0.1F, variation.walk_speed_mult);
  neutral.cycle_phase = 0.25F;
  neutral.locomotion_blend = 1.0F;

  auto turning = neutral;
  turning.turn_amount = 0.8F;

  Render::GL::HumanoidPose neutral_pose{};
  Render::GL::HumanoidPose turning_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      777U, 0.25F, neutral, variation, neutral_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      777U, 0.25F, turning, variation, turning_pose);

  float const neutral_twist = neutral_pose.shoulder_l.z() - neutral_pose.shoulder_r.z();
  float const turning_twist = turning_pose.shoulder_l.z() - turning_pose.shoulder_r.z();
  EXPECT_GT(turning_twist, neutral_twist + 0.01F);
  EXPECT_GT(turning_pose.pelvis_pos.x(), neutral_pose.pelvis_pos.x());
}

TEST(HumanoidPrepare, AccelerationShapesLeanStrideAndBrakingSink) {
  Render::GL::VariationParams const variation =
      Render::GL::VariationParams::from_seed(991U);

  Render::GL::HumanoidGaitDescriptor accelerating{};
  accelerating.state = Render::GL::HumanoidMotionState::Walk;
  accelerating.normalized_speed = 1.0F;
  accelerating.cycle_time = 0.92F / std::max(0.1F, variation.walk_speed_mult);
  accelerating.cycle_phase = 0.30F;
  accelerating.locomotion_blend = 1.0F;
  accelerating.acceleration = 1.5F;

  auto braking = accelerating;
  braking.acceleration = -1.5F;

  Render::GL::HumanoidPose accelerating_pose{};
  Render::GL::HumanoidPose braking_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      991U, 0.30F, accelerating, variation, accelerating_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      991U, 0.30F, braking, variation, braking_pose);

  float const accelerating_stride =
      std::abs(accelerating_pose.foot_l.z() - accelerating_pose.foot_r.z());
  float const braking_stride =
      std::abs(braking_pose.foot_l.z() - braking_pose.foot_r.z());
  EXPECT_GT(accelerating_pose.shoulder_l.z(), braking_pose.shoulder_l.z() + 0.01F);
  EXPECT_GT(accelerating_pose.pelvis_pos.y(), braking_pose.pelvis_pos.y() + 0.005F);
  EXPECT_GT(accelerating_stride, braking_stride + 0.01F);
}

TEST(HumanoidPrepare, TurnSignalCreatesInnerOuterStrideAsymmetry) {
  Render::GL::VariationParams const variation =
      Render::GL::VariationParams::from_seed(555U);

  Render::GL::HumanoidGaitDescriptor neutral{};
  neutral.state = Render::GL::HumanoidMotionState::Walk;
  neutral.normalized_speed = 1.0F;
  neutral.cycle_time = 0.92F / std::max(0.1F, variation.walk_speed_mult);
  neutral.cycle_phase = 0.25F;
  neutral.locomotion_blend = 1.0F;

  Render::GL::HumanoidGaitDescriptor turning{};
  turning = neutral;
  turning.turn_amount = 0.8F;

  Render::GL::HumanoidPose neutral_pose{};
  Render::GL::HumanoidPose turning_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      555U, 0.25F, neutral, variation, neutral_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      555U, 0.25F, turning, variation, turning_pose);

  auto const reach_ratio = [](const Render::GL::HumanoidPose& pose) {
    return std::abs(pose.foot_l.z()) / std::max(1.0e-4F, std::abs(pose.foot_r.z()));
  };
  EXPECT_GT(reach_ratio(turning_pose), reach_ratio(neutral_pose) * 1.05F);
  EXPECT_LT(turning_pose.foot_l.x(), turning_pose.foot_r.x());
}

TEST(HumanoidPrepare, RunPoseCanEnterFlightPhaseWhileWalkKeepsSupport) {
  Render::GL::VariationParams const variation =
      Render::GL::VariationParams::from_seed(6600U);

  Render::GL::HumanoidGaitDescriptor walk{};
  walk.state = Render::GL::HumanoidMotionState::Walk;
  walk.normalized_speed = 1.0F;
  walk.cycle_time = 0.90F / std::max(0.1F, variation.walk_speed_mult);
  walk.cycle_phase = 0.48F;
  walk.locomotion_blend = 1.0F;
  walk.stride_distance = 2.35F * walk.cycle_time;

  auto run = walk;
  run.state = Render::GL::HumanoidMotionState::Run;
  run.run_blend = 1.0F;
  run.cycle_time = 0.52F / std::max(0.1F, variation.walk_speed_mult);
  run.stride_distance = 5.10F * run.cycle_time;

  Render::GL::HumanoidPose walk_pose{};
  Render::GL::HumanoidPose run_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      6600U, 0.48F, walk, variation, walk_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      6600U, 0.48F, run, variation, run_pose);

  float const walk_ground =
      Render::GL::HumanProportions::GROUND_Y + walk_pose.foot_y_offset;
  float const run_ground =
      Render::GL::HumanProportions::GROUND_Y + run_pose.foot_y_offset;

  auto const sole_y = [](float ankle_y, float pitch) {
    return ankle_y - Animation::humanoid_foot_contact_lift(pitch);
  };

  EXPECT_TRUE(
      sole_y(walk_pose.foot_l.y(), walk_pose.foot_pitch_l) <= walk_ground + 0.002F ||
      sole_y(walk_pose.foot_r.y(), walk_pose.foot_pitch_r) <= walk_ground + 0.002F);
  EXPECT_GT(sole_y(run_pose.foot_l.y(), run_pose.foot_pitch_l), run_ground + 0.004F);
  EXPECT_GT(sole_y(run_pose.foot_r.y(), run_pose.foot_pitch_r), run_ground + 0.004F);
}

TEST(HumanoidPrepare, TemplatePrewarmRenderLeavesHumanoidAnimationStateUntouched) {
  ModelPrewarmRenderer const renderer;
  Engine::Core::StandaloneEntity entity_scratch(9);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>();
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->owner_id = 1;
  unit->max_health = 100;
  unit->health = 100;

  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->position = {0.0F, 0.0F, 0.0F};
  transform->rotation = {0.0F, 0.0F, 0.0F};
  transform->scale = {1.0F, 1.0F, 1.0F};

  auto* humanoid_state =
      entity.add_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(humanoid_state, nullptr);
  humanoid_state->initialized = true;
  humanoid_state->idle_duration = 1.5F;
  humanoid_state->last_sample_time = 5.0F;
  humanoid_state->locomotion.initialized = true;
  humanoid_state->locomotion.phase = 0.42F;
  humanoid_state->locomotion.phase_bias = 0.11F;
  humanoid_state->locomotion.filtered_speed = 0.65F;
  humanoid_state->locomotion.filtered_acceleration = -0.25F;
  humanoid_state->locomotion.filtered_turn = 0.30F;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &entity;
  ctx.template_prewarm = true;
  ctx.force_single_soldier = true;
  ctx.animation_time = 8.0F;

  Render::GL::TemplateRecorder recorder;
  renderer.render(ctx, recorder);

  EXPECT_FLOAT_EQ(humanoid_state->idle_duration, 1.5F);
  EXPECT_FLOAT_EQ(humanoid_state->last_sample_time, 5.0F);
  EXPECT_FLOAT_EQ(humanoid_state->locomotion.phase, 0.42F);
  EXPECT_FLOAT_EQ(humanoid_state->locomotion.phase_bias, 0.11F);
  EXPECT_FLOAT_EQ(humanoid_state->locomotion.filtered_speed, 0.65F);
  EXPECT_FLOAT_EQ(humanoid_state->locomotion.filtered_acceleration, -0.25F);
  EXPECT_FLOAT_EQ(humanoid_state->locomotion.filtered_turn, 0.30F);
}

TEST(HumanoidPrepare, WalkRunTransitionKeepsPlaybackGroundingCoherent) {
  auto const archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;

  Render::Creature::HumanoidAnimationStateComponent persistent{};
  Render::Humanoid::HumanoidLocomotionInputs inputs{};
  inputs.variation = Render::GL::VariationParams::from_seed(2222U);
  inputs.entity_forward = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.locomotion_direction = QVector3D(0.0F, 0.0F, 1.0F);
  inputs.individuality.gait_phase_offset = 0.125F;
  inputs.persistent_state = &persistent;
  inputs.allow_persistent_update = true;
  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Walk;
  inputs.animation_time = 1.40F;
  inputs.move_speed = 2.35F;

  auto const walking = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  inputs.anim.movement_state = Render::Creature::MovementAnimationState::Run;
  inputs.animation_time += 1.0F / 60.0F;
  inputs.move_speed = 5.10F;
  auto const running = Render::Humanoid::build_humanoid_locomotion_state(inputs);

  Render::GL::HumanoidAnimationContext walk_ctx{};
  walk_ctx.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  walk_ctx.gait.state = walking.gait.state;
  walk_ctx.gait = walking.gait;

  Render::GL::HumanoidAnimationContext run_ctx{};
  run_ctx.inputs.movement_state = Render::Creature::MovementAnimationState::Run;
  run_ctx.gait.state = running.gait.state;
  run_ctx.gait = running.gait;

  Render::GL::HumanoidPose walk_pose{};
  Render::GL::HumanoidPose run_pose{};
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      2222U, inputs.animation_time, walking.gait, inputs.variation, walk_pose);
  Render::GL::HumanoidRendererBase::compute_locomotion_pose(
      2222U, inputs.animation_time, running.gait, inputs.variation, run_pose);

  auto const walk_contact = Render::Creature::Pipeline::grounded_humanoid_contact_y(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, walk_pose, walk_ctx);
  auto const run_contact = Render::Creature::Pipeline::grounded_humanoid_contact_y(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, run_pose, run_ctx);

  EXPECT_LT(std::abs(Render::Creature::Pipeline::humanoid_phase_for_anim(walk_ctx) -
                     Render::Creature::Pipeline::humanoid_phase_for_anim(run_ctx)),
            0.08F);
  // At this point of the stride a runner has both feet off the ground.
  EXPECT_LT(std::abs(walk_contact - run_contact), 0.15F);
}

TEST(HumanoidPrepare, FormationAmbientIdlesStaggerAndRotatePerSoldier) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;
  ctx.force_humanoid_lod = true;
  ctx.forced_humanoid_lod = Render::Creature::CreatureLOD::Full;

  Engine::Core::StandaloneEntity entity_scratch(4242);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 2.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->render_individuals_per_unit_override = 12;
  entity.add_component<Engine::Core::TransformComponent>();
  ctx.entity = &entity;

  std::array<std::unordered_set<std::uint16_t>, 12> variants_by_soldier;
  std::unordered_set<std::uint16_t> concurrently_active_variants;
  bool saw_staggered_activation = false;
  bool saw_distinct_concurrent_variants = false;

  constexpr float k_step = Animation::k_ambient_max_step;
  for (std::uint32_t frame = 0U; frame < 1600U; ++frame) {
    Render::GL::AnimationInputs anim{};
    anim.time = static_cast<float>(frame) * k_step;
    anim.idle_duration = anim.time;
    ctx.animation_time = anim.time;

    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(frame), prep);

    std::size_t active_count = 0U;
    concurrently_active_variants.clear();
    for (auto const& request : prep.bodies.requests()) {
      auto const variant = request.full_body_blend.active()
                               ? request.full_body_blend.clip_id
                               : request.clip_id;
      if (variant == Animation::k_humanoid_idle_clip ||
          variant == Animation::k_unmapped_clip) {
        continue;
      }
      ++active_count;
      ASSERT_LT(request.instance_index, variants_by_soldier.size());
      variants_by_soldier[request.instance_index].insert(variant);
      concurrently_active_variants.insert(variant);
    }
    saw_staggered_activation =
        saw_staggered_activation ||
        (active_count > 0U && active_count < variants_by_soldier.size());
    saw_distinct_concurrent_variants =
        saw_distinct_concurrent_variants || concurrently_active_variants.size() >= 2U;
  }

  EXPECT_TRUE(saw_staggered_activation);
  EXPECT_TRUE(saw_distinct_concurrent_variants);
  for (std::size_t soldier = 0; soldier < variants_by_soldier.size(); ++soldier) {
    EXPECT_EQ(variants_by_soldier[soldier].size(), 7U)
        << "soldier " << soldier << " did not rotate through every ambient idle";
  }
}

TEST(HumanoidPrepare, PopulationLodKeepsRepresentativesAcrossFormationFootprint) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;
  ctx.max_rendered_individuals = 4;

  Engine::Core::StandaloneEntity entity_scratch(43);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->render_individuals_per_unit_override = 16;
  entity.add_component<Engine::Core::TransformComponent>();
  ctx.entity = &entity;

  Render::GL::AnimationInputs const anim{};
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  ASSERT_EQ(prep.bodies.requests().size(), 4U);
  EXPECT_EQ(prep.bodies.requests().front().instance_index, 0U);
  EXPECT_EQ(prep.bodies.requests().back().instance_index, 15U);
}

TEST(HumanoidPrepare, SwordAttackRecoveryStaysOnOutgoingClipBeforeIdle) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(42);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  auto* persistent =
      entity.add_component<Render::Creature::HumanoidAnimationStateComponent>();
  ASSERT_NE(persistent, nullptr);
  ctx.entity = &entity;

  Render::GL::AnimationInputs attack_anim{};
  attack_anim.time = 2.5F;
  attack_anim.is_attacking = true;
  attack_anim.is_melee = true;
  attack_anim.attack_family = Engine::Core::CombatAttackFamily::Sword;
  attack_anim.combat_phase = Render::GL::CombatAnimPhase::Recover;
  attack_anim.combat_phase_progress = 0.35F;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, attack_anim, test_runtime(0U), prep);

  auto const& attack_requests = prep.bodies.requests();
  ASSERT_EQ(attack_requests.size(), 1U);
  EXPECT_EQ(attack_requests.front().state,
            Render::Creature::AnimationStateId::AttackSword);
  float const attack_phase = attack_requests.front().phase;

  Render::GL::AnimationInputs recover_anim = attack_anim;
  recover_anim.time += 0.06F;
  recover_anim.is_attacking = false;
  recover_anim.combat_phase = Render::GL::CombatAnimPhase::Idle;
  recover_anim.combat_phase_progress = 0.0F;

  prep.clear();
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, recover_anim, test_runtime(1U), prep);

  auto const& recover_requests = prep.bodies.requests();
  ASSERT_EQ(recover_requests.size(), 1U);
  EXPECT_EQ(recover_requests.front().state,
            Render::Creature::AnimationStateId::AttackSword);
  EXPECT_GT(recover_requests.front().phase, attack_phase);

  Render::GL::AnimationInputs idle_anim = recover_anim;
  idle_anim.time += 0.28F;

  prep.clear();
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, idle_anim, test_runtime(2U), prep);

  auto const& idle_requests = prep.bodies.requests();
  ASSERT_EQ(idle_requests.size(), 1U);
  EXPECT_EQ(idle_requests.front().state,
            Render::Creature::AnimationStateId::AttackSword);
  EXPECT_TRUE(persistent->combat_visual.active);

  Render::GL::AnimationInputs settled_anim = idle_anim;
  settled_anim.time += 0.20F;

  prep.clear();
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, settled_anim, test_runtime(3U), prep);

  auto const& settled_requests = prep.bodies.requests();
  ASSERT_EQ(settled_requests.size(), 1U);
  EXPECT_EQ(settled_requests.front().state, Render::Creature::AnimationStateId::Idle);
}

TEST(HumanoidPrepare,
     PreparedSingleSoldierRequestProjectsToTerrainBeforeSubmitContactGrounding) {
  ScopedFlatTerrain const terrain(2.75F);

  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.model.translate(0.4F, 8.0F, -0.2F);
  ctx.force_single_soldier = true;

  Render::GL::AnimationInputs anim{};
  anim.time = 0.0F;
  anim.movement_state = Render::Creature::MovementAnimationState::Idle;
  anim.is_attacking = false;
  anim.is_melee = false;
  anim.is_in_hold_mode = false;
  anim.is_exiting_hold = false;
  anim.hold_exit_progress = 0.0F;
  anim.combat_phase = Render::GL::CombatAnimPhase::Idle;
  anim.combat_phase_progress = 0.0F;
  anim.attack_variant = 0;
  anim.is_hit_reacting = false;
  anim.hit_reaction_intensity = 0.0F;
  anim.is_healing = false;
  anim.healing_target_dx = 0.0F;
  anim.healing_target_dz = 0.0F;
  anim.is_constructing = false;
  anim.construction_progress = 0.0F;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(1U), prep);

  auto const requests = prep.bodies.requests();
  ASSERT_EQ(requests.size(), 1U);
  EXPECT_FALSE(requests[0].world_already_grounded);
  EXPECT_NEAR(requests[0].world.map(QVector3D(0.0F, 0.0F, 0.0F)).y(), 2.75F, 0.0001F);
}

TEST(HumanoidPrepare,
     PreparedMovingSingleSoldierVisibleGeometryTouchesTerrainAfterSubmit) {
  ScopedFlatTerrain const terrain(1.5F);

  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.model.translate(-0.1F, 6.0F, 0.3F);
  ctx.force_single_soldier = true;

  Render::GL::AnimationInputs anim{};
  anim.time = 0.23F;
  anim.movement_state = Render::Creature::MovementAnimationState::Walk;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(1U), prep);

  CountingSubmitter sink;
  Render::Creature::Pipeline::submit_preparation(prep, sink);

  ASSERT_EQ(sink.rigged_calls, 1);
  ASSERT_EQ(sink.rigged_world_y.size(), 1U);
  EXPECT_NEAR(sink.rigged_world_y.front(), 1.5F, 0.1F);
}

TEST(HumanoidPrepare,
     InfantryMovementStateDrivesRequestEvenWhenLegacyBooleansAreStale) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(77);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.time = 0.25F;
  anim.movement_state = Render::Creature::MovementAnimationState::Idle;
  anim.movement_state = Render::Creature::MovementAnimationState::Walk;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(1U), prep);

  auto const requests = prep.bodies.requests();
  ASSERT_FALSE(requests.empty());
  EXPECT_EQ(requests.front().state, Render::Creature::AnimationStateId::Walk);
}

TEST(HumanoidPrepare,
     RaceWindowInitializedSnapshotDrivesWalkEvenWhenSnapshotValidFalse) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 11.0F;

  Engine::Core::StandaloneEntity entity_scratch(901);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 2.2F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  transform->position = {0.0F, 0.0F, 0.0F};

  motion->initialized = true;
  motion->snapshot_valid = false;
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->has_navigation_intent = true;
  motion->direction_x = 0.0F;
  motion->direction_z = 1.0F;
  motion->speed = 2.2F;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state))
      << "initialized snapshot must drive walk even when snapshot_valid=false";
  EXPECT_TRUE(anim.visual_movement.is_authoritative);

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Walk)
      << "infantry must play Walk clip during race window, not slide in Idle";
}

TEST(HumanoidPrepare, RaceWindowSnapshotRunFlagDrivesRunningEvenWithoutLiveStamina) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.animation_time = 12.0F;

  Engine::Core::StandaloneEntity entity_scratch(902);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 4.0F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  auto* motion = entity.add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(motion, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  transform->position = {0.0F, 0.0F, 0.0F};
  motion->initialized = true;
  motion->snapshot_valid = false;
  motion->set_state(Engine::Core::MotionPresentationState::Run);
  motion->direction_x = 0.0F;
  motion->direction_z = 1.0F;
  motion->speed = 4.0F;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_TRUE(Render::Creature::is_running_animation(anim.movement_state))
      << "is_running must be sourced from initialized snapshot, not live stamina";

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);
  ASSERT_FALSE(prep.bodies.requests().empty());
  EXPECT_EQ(prep.bodies.requests().front().state,
            Render::Creature::AnimationStateId::Run);
}

TEST(HumanoidPrepare, AStruckManGivesOverHisHipsAndStandsWhereHeStood) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(421);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  transform->position = {2.0F, 0.0F, 3.0F};
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.movement_state = Render::Creature::MovementAnimationState::Idle;
  // A commander led in person: the simulation alone moves his feet.
  anim.simulation_owns_root_motion = true;
  auto const drawn = [&] {
    Render::Humanoid::HumanoidPreparation prep;
    Render::Humanoid::prepare_humanoid_instances(
        owner, ctx, anim, test_runtime(1U), prep);
    return prep.bodies.requests().front();
  };
  auto const standing = drawn();
  EXPECT_TRUE(standing.trunk_give_degrees.isNull());

  anim.is_hit_reacting = true;
  anim.hit_reaction_intensity = 1.0F;
  anim.hit_reaction_progress =
      Animation::impact_peak(Engine::Core::HitReactionKind::Flinch);
  anim.hit_recoil_x = 0.2F;
  auto const struck = drawn();

  EXPECT_NEAR(struck.trunk_give_degrees.x(), 16.0F, 0.1F)
      << "he bends the way the blow went";
  EXPECT_NEAR(struck.trunk_give_degrees.y(), 0.0F, 0.1F);
  EXPECT_LT((struck.world.column(3) - standing.world.column(3)).length(), 1.0e-4F);
  EXPECT_LT((struck.world.column(1) - standing.world.column(1)).length(), 1.0e-4F)
      << "a flinch bends the man, it does not tip or squash him";
  EXPECT_FLOAT_EQ(struck.trunk_turn_degrees, 0.0F);

  anim.hit_twist = 1.0F;
  EXPECT_NEAR(drawn().trunk_turn_degrees, 17.0F, 0.1F)
      << "a cut across him brings his shoulders round with it";
  anim.hit_twist = 0.0F;

  // The simulation goes on calling him the hero of his last action after it is
  // over. That used to cost a rival every recoil from his first blow on.
  anim.has_authored_action_clip = true;
  anim.authored_action_clip = Animation::k_humanoid_rpg_sword_slash_left_clip;
  EXPECT_NEAR(drawn().trunk_give_degrees.x(), 16.0F, 0.1F);

  anim.is_attacking = true;
  anim.has_authored_action_phase = true;
  EXPECT_NEAR(drawn().trunk_give_degrees.x(), 8.0F, 0.1F)
      << "in mid-blow the blade is traced from the clip, so he gives less";

  anim.has_authored_action_clip = false;
  anim.is_attacking = false;
  anim.has_authored_action_phase = false;
  anim.defensive_layout_amount = 1.0F;
  EXPECT_TRUE(drawn().trunk_give_degrees.isNull())
      << "an arrow on the roof of a testudo does not shake the men under it";
}

TEST(HumanoidPrepare, FogHiddenMemberIsRejectedBeforeBodyPreparation) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(422);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  transform->position = {0.0F, 0.0F, 0.0F};
  ctx.entity = &entity;

  Game::Map::VisibilityService::Snapshot snapshot;
  snapshot.initialized = true;
  snapshot.width = 3;
  snapshot.height = 3;
  snapshot.tile_size = 1.0F;
  snapshot.half_width = 1.0F;
  snapshot.half_height = 1.0F;
  snapshot.cells.assign(
      9U, static_cast<std::uint8_t>(Game::Map::VisibilityState::Explored));
  Render::GL::SubmissionVisibilityPolicy visibility_policy;
  visibility_policy.reset(nullptr, &snapshot);
  ctx.submission_visibility = &visibility_policy;
  ctx.submission_fog_mode = Render::GL::SubmissionFogMode::VisibleOnly;

  auto& runtime = test_runtime(0U);
  runtime.reset_stats();
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, Render::GL::AnimationInputs{}, runtime, prep);

  EXPECT_TRUE(prep.bodies.requests().empty());
  EXPECT_EQ(runtime.stats.soldiers_skipped_fog, 1U);
}

TEST(HumanoidPrepare, SoldierUsesCentralFrustumGuardBandAtScreenEdge) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(423);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  auto* transform = entity.add_component<Engine::Core::TransformComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(transform, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  transform->position = {3.8F, 0.0F, 0.0F};
  ctx.entity = &entity;

  Render::GL::Camera camera;
  camera.set_perspective(60.0F, 1.0F, 0.1F, 100.0F);
  camera.look_at(
      QVector3D(0.0F, 0.0F, 5.0F), QVector3D(0.0F, 0.0F, 0.0F), QVector3D(0, 1, 0));
  ASSERT_FALSE(camera.is_in_frustum(
      QVector3D(transform->position.x, transform->position.y, transform->position.z),
      0.6F));

  Render::GL::SubmissionVisibilityPolicy visibility_policy;
  visibility_policy.reset(&camera, nullptr);
  ctx.camera = &camera;
  ctx.submission_visibility = &visibility_policy;
  ctx.submission_fog_mode = Render::GL::SubmissionFogMode::Ignore;

  Render::GL::reset_humanoid_render_stats();
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, Render::GL::AnimationInputs{}, test_runtime(0U), prep);

  EXPECT_EQ(prep.bodies.requests().size(), 1U);
  EXPECT_EQ(Render::GL::get_humanoid_render_stats().soldiers_skipped_frustum, 0U);
}

} // namespace

TEST(CombatRootPose, ADroppedLungeIsWalkedOutOfInsteadOfPopping) {
  using namespace Render::Humanoid;
  constexpr float k_dt = 1.0F / 60.0F;
  CombatRootMemory body{
      .time = 1.0F,
      .wanted = {.offset = {0.27F, 0.0F}, .pitch_degrees = 8.0F, .in_a_swing = true}};
  auto before = body.shown();
  float longest = 0.0F;
  for (int frame = 1; frame <= 30; ++frame) {
    body = follow_combat_root(body, {}, 1.0F + static_cast<float>(frame) * k_dt);
    auto const now = body.shown();
    float const step = before.offset.x() - now.offset.x();
    EXPECT_GE(step, 0.0F) << "frame " << frame;
    EXPECT_LT(now.pitch_degrees, before.pitch_degrees + 1.0e-4F);
    longest = std::max(longest, step);
    before = now;
  }
  EXPECT_LT(longest, 0.035F) << "he pops";
  EXPECT_NEAR(before.offset.x(), 0.0F, 0.003F);
  EXPECT_NEAR(before.pitch_degrees, 0.0F, 0.1F);
}

// A strike runs on unseen while he flinches. When the flinch is over it is a third
// of the way through its windup.
TEST(CombatRootPose, AStrikeThatShowsAgainHalfwayDoesNotJerkHim) {
  using namespace Render::Humanoid;
  constexpr float k_dt = 1.0F / 30.0F;
  CombatRootMemory body{};
  body = follow_combat_root(
      body,
      {.offset = {0.0F, -0.04F}, .pitch_degrees = -3.0F, .in_a_swing = true},
      k_dt);
  EXPECT_LT(std::abs(body.shown().offset.y()), 0.01F);
  EXPECT_LT(std::abs(body.shown().pitch_degrees), 1.0F);
}

TEST(CombatRootPose, AnAuthoredStepPassesThroughUnchanged) {
  using namespace Render::Humanoid;
  CombatRootMemory body{};
  for (int frame = 1; frame <= 5; ++frame) {
    CombatRootPose const wanted{
        .offset = {0.0F, -0.10F * static_cast<float>(frame) / 5.0F}};
    body = follow_combat_root(body, wanted, static_cast<float>(frame) / 60.0F);
    EXPECT_NEAR(body.shown().offset.y(), wanted.offset.y(), 1.0e-5F)
        << "frame " << frame;
  }
}

TEST(CombatRootPose, AStepTakenWhileHeStillSettlesIsNotHeldUp) {
  using namespace Render::Humanoid;
  constexpr float k_dt = 1.0F / 60.0F;
  // Thrown out of a lunge he steps the other way. What is left of the lunge fades
  // out under the step.
  CombatRootMemory body{.wanted = {.offset = {0.0F, 0.27F}}};
  float before = body.shown().offset.y();
  for (int frame = 1; frame <= 24; ++frame) {
    CombatRootPose const wanted{
        .offset = {0.0F, -0.15F * std::min(1.0F, static_cast<float>(frame) / 12.0F)}};
    body = follow_combat_root(body, wanted, static_cast<float>(frame) * k_dt);
    float const now = body.shown().offset.y();
    EXPECT_LT(now, before + 1.0e-5F) << "he turns back at frame " << frame;
    before = now;
  }
  EXPECT_NEAR(before, -0.15F, 0.01F);
}

TEST(CombatRootPose, ABlowShowsAtOnceAndASecondOneRunsOnFromTheFirst) {
  using namespace Render::Humanoid;
  constexpr float k_dt = 1.0F / 60.0F;
  auto const bent = [](float give) {
    return CombatRootPose{.give_degrees = {0.0F, give}};
  };
  auto const one = follow_combat_root({}, bent(16.0F), k_dt);
  EXPECT_GT(one.shown().give_degrees.y(), 6.0F) << "nothing to see on the first frame";
  auto const two = follow_combat_root(one, bent(16.0F), 2.0F * k_dt);
  EXPECT_GT(two.shown().give_degrees.y(), 10.0F);

  // Struck again from the other side at the height of it.
  auto const turned = follow_combat_root(two, bent(-16.0F), 3.0F * k_dt);
  EXPECT_LT(std::abs(turned.shown().give_degrees.y() - two.shown().give_degrees.y()),
            13.0F);
}

TEST(AnimationCoreActionManifest, DeathSinkProgressOnlyReportsWhileTheBodyIsDead) {
  auto const dying = Animation::resolve_humanoid_action_sample({
      .death = {.active = true,
                .dying = true,
                .state_time = 0.5F,
                .state_duration = 1.0F,
                .sink_progress = 0.7F},
  });
  EXPECT_TRUE(dying.is_dying);
  EXPECT_FLOAT_EQ(dying.death_sink_progress, 0.0F);

  auto const sinking = Animation::resolve_humanoid_action_sample({
      .death = {.active = true, .dying = false, .sink_progress = 0.7F},
  });
  EXPECT_TRUE(sinking.is_dead);
  EXPECT_FLOAT_EQ(sinking.death_progress, 1.0F);
  EXPECT_FLOAT_EQ(sinking.death_sink_progress, 0.7F);

  auto const settled = Animation::resolve_humanoid_action_sample({
      .death = {.active = true, .dying = false},
  });
  EXPECT_FLOAT_EQ(settled.death_sink_progress, 0.0F);
}

namespace {

struct CasualtyScene {
  Engine::Core::StandaloneEntity scratch{1};
  Engine::Core::TransformComponent* transform{nullptr};
  Engine::Core::SoldierCasualtyAnimationComponent* casualties{nullptr};

  CasualtyScene() {
    auto& entity = scratch.entity();
    auto* unit = entity.add_component<Engine::Core::UnitComponent>(75, 100, 0.0F, 0.0F);
    unit->spawn_type = Game::Units::SpawnType::Spearman;
    unit->nation_id = Game::Systems::NationID::Carthage;
    unit->render_individuals_per_unit_override = 4;
    transform = entity.add_component<Engine::Core::TransformComponent>();
    transform->scale = {1.0F, 1.0F, 1.0F};
    casualties =
        entity.add_component<Engine::Core::SoldierCasualtyAnimationComponent>();
    casualties->entries.push_back({
        .slot_index = 0U,
        .profile = Engine::Core::DeathSequenceProfile::Infantry,
        .state = Engine::Core::DeathSequenceState::DeadHold,
        .state_time = 0.5F,
        .state_duration = 1.0F,
        .dead_hold_duration = 8.0F,
        .sequence_variant = 0U,
    });
  }
};

auto is_corpse_request(const Render::Creature::CreatureRenderRequest& req) -> bool {
  return req.state == Render::Creature::AnimationStateId::Die ||
         req.state == Render::Creature::AnimationStateId::Dead;
}

auto request_origin(const Render::Humanoid::HumanoidPreparation& prep,
                    bool corpse) -> QVector3D {
  auto const found = std::find_if(
      prep.bodies.requests().begin(),
      prep.bodies.requests().end(),
      [corpse](auto const& req) { return is_corpse_request(req) == corpse; });
  EXPECT_NE(found, prep.bodies.requests().end());
  return found == prep.bodies.requests().end() ? QVector3D{}
                                               : found->world.map(QVector3D{});
}

} // namespace

TEST(HumanoidPrepare, ASettledCasualtyStaysWhereItFellWhenTheSquadMarchesOn) {
  ScopedFlatTerrain const terrain(0.0F);
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  CasualtyScene scene;
  ctx.entity = &scene.scratch.entity();

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, Render::GL::AnimationInputs{}, test_runtime(0U), prep);
  QVector3D const corpse_before = request_origin(prep, true);
  QVector3D const survivor_before = request_origin(prep, false);

  scene.transform->position.x += 6.0F;
  scene.transform->position.z -= 2.5F;
  scene.transform->rotation.y += 90.0F;
  prep.clear();
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, Render::GL::AnimationInputs{}, test_runtime(1U), prep);
  QVector3D const corpse_after = request_origin(prep, true);
  QVector3D const survivor_after = request_origin(prep, false);

  EXPECT_GT(survivor_after.distanceToPoint(survivor_before), 5.0F);
  EXPECT_LT(corpse_after.distanceToPoint(corpse_before), 0.01F);
}

TEST(HumanoidPrepare, ASinkingCasualtyDescendsBelowItsSettledRest) {
  ScopedFlatTerrain const terrain(0.0F);
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  CasualtyScene scene;
  ctx.entity = &scene.scratch.entity();

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, Render::GL::AnimationInputs{}, test_runtime(0U), prep);
  QVector3D const settled = request_origin(prep, true);

  auto& entry = scene.casualties->entries.front();
  entry.state = Engine::Core::DeathSequenceState::Sinking;
  entry.state_time = 0.8F;
  entry.sink_duration = 1.6F;
  prep.clear();
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, Render::GL::AnimationInputs{}, test_runtime(1U), prep);
  QVector3D const half_sunk = request_origin(prep, true);

  float const expected_drop = -Render::Creature::Pipeline::corpse_sink_offset(
      Render::Creature::Pipeline::CreatureKind::Humanoid, 0.5F);
  EXPECT_GT(expected_drop, 0.2F);
  EXPECT_NEAR(settled.y() - half_sunk.y(), expected_drop, 0.02F);
  EXPECT_NEAR(settled.x(), half_sunk.x(), 0.01F);
  EXPECT_NEAR(settled.z(), half_sunk.z(), 0.01F);
}

TEST(HumanoidPrepare, ALaunchedCasualtyStaysLandedWhenItStartsSinking) {
  ScopedFlatTerrain const terrain(0.0F);
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.allow_template_cache = false;

  CasualtyScene scene;
  ctx.entity = &scene.scratch.entity();
  auto& entry = scene.casualties->entries.front();
  entry.state = Engine::Core::DeathSequenceState::DeadHold;
  entry.state_time = 7.9F;
  entry.launched = true;
  entry.launch_velocity_x = 7.0F;
  entry.launch_velocity_y = 8.0F;
  entry.launch_velocity_z = 2.0F;
  entry.launch_pitch_speed = 250.0F;
  entry.launch_roll_speed = -110.0F;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, Render::GL::AnimationInputs{}, test_runtime(0U), prep);
  QVector3D const landed = request_origin(prep, true);

  entry.state = Engine::Core::DeathSequenceState::Sinking;
  entry.state_time = 0.0F;
  prep.clear();
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, Render::GL::AnimationInputs{}, test_runtime(1U), prep);
  QVector3D const sinking = request_origin(prep, true);

  EXPECT_LT(landed.distanceToPoint(sinking), 0.02F);
}

namespace {

struct GuardShieldFacingCase {
  Render::GL::ShieldFormationPose pose;
  std::string_view clip;
  QVector3D threat;
  // Which way a roof shield tips off level, when it does.
  QVector3D tips{};
};

constexpr auto k_guard_shield_hand_bone =
    static_cast<std::size_t>(Render::Humanoid::HumanoidBone::HandL);

struct ShieldCase {
  const char* name;
  Render::Creature::StaticAttachmentSpec attachment;
  float handle_z;
  float half_width;
  float half_height;
};

auto issued_shields() -> std::array<ShieldCase, 2> {
  // Measure from the actual board to the centre of its rear handle.
  constexpr std::uint8_t k_base_role = 6;
  return {{
      {"roman_scutum",
       Render::GL::roman_scutum_make_static_attachment(k_base_role),
       -0.034F - 0.065F,
       0.36F,
       0.55F},
      {"carthage_shield",
       Render::GL::carthage_shield_make_static_attachment({}, k_base_role),
       -0.030F,
       0.5525F,
       0.5525F},
  }};
}

auto baked_left_hand_skin(Render::Humanoid::BakeProfile profile,
                          std::string_view clip_name) -> std::optional<QMatrix4x4> {
  auto const& recipe = Render::Humanoid::humanoid_bake_recipe(profile);
  if (recipe.bake_clip_frame == nullptr) {
    return std::nullopt;
  }
  for (std::size_t i = 0; i < recipe.clips.size(); ++i) {
    if (recipe.clips[i].name != clip_name) {
      continue;
    }
    std::vector<QMatrix4x4> palettes;
    recipe.bake_clip_frame(i, 0U, palettes, nullptr);
    if (palettes.size() <= k_guard_shield_hand_bone) {
      return std::nullopt;
    }
    QMatrix4x4 const bind_hand =
        Render::Humanoid::humanoid_bind_palette()[k_guard_shield_hand_bone];
    return palettes[k_guard_shield_hand_bone] * bind_hand.inverted();
  }
  return std::nullopt;
}

} // namespace

TEST(HumanoidGuardShield, ShieldFrontFacesTheThreatInEveryGuardPose) {
  using Pose = Render::GL::ShieldFormationPose;
  constexpr QVector3D k_forward{0.0F, 0.0F, 1.0F};
  constexpr QVector3D k_left{-1.0F, 0.0F, 0.0F};
  constexpr QVector3D k_right{1.0F, 0.0F, 0.0F};
  constexpr QVector3D k_up{0.0F, 1.0F, 0.0F};
  std::array<GuardShieldFacingCase, 13> const cases{{
      {Pose::GuardDefault, "hold", k_forward},
      {Pose::GuardDefault, "idle", k_forward},
      {Pose::GuardDefault, "riding_idle", k_forward},
      {Pose::RomanFront, "hold", k_forward},
      {Pose::CarthageFront, "hold", k_forward},
      {Pose::RomanFront, "testudo_front", k_forward},
      {Pose::RomanTop, "testudo_top", k_up},
      {Pose::RomanLeft, "testudo_left", k_up, k_left},
      {Pose::RomanRight, "testudo_right", k_up, k_right},
      {Pose::RomanRear, "testudo_rear", k_up, -k_forward},
      {Pose::CarthageFront, "carthage_shield_wall_front", k_forward},
      {Pose::CarthageLeft, "carthage_shield_wall_left", k_left},
      {Pose::CarthageRight, "carthage_shield_wall_right", k_right},
  }};

  auto const shields = issued_shields();

  for (auto const& shield : shields) {
    for (auto const profile : {Render::Humanoid::BakeProfile::SwordReady,
                               Render::Humanoid::BakeProfile::Skeleton}) {
      for (auto const& c : cases) {
        auto const hand_skin = baked_left_hand_skin(profile, c.clip);
        ASSERT_TRUE(hand_skin.has_value()) << c.clip;
        auto const board = *hand_skin * shield.attachment.local_offset;
        QVector3D const front =
            board.mapVector(QVector3D(0.0F, 0.0F, 1.0F)).normalized();
        EXPECT_GT(QVector3D::dotProduct(front, c.threat), 0.4F)
            << shield.name << " " << c.clip << " pose " << static_cast<int>(c.pose)
            << " profile " << static_cast<int>(profile)
            << ": the painted face must look at the threat, front (" << front.x()
            << ", " << front.y() << ", " << front.z() << ")";
        if (!c.tips.isNull()) {
          EXPECT_GT(QVector3D::dotProduct(front, c.tips), 0.08F)
              << shield.name << " " << c.clip
              << ": the roof domes, so this tile sheds outward; front (" << front.x()
              << ", " << front.y() << ", " << front.z() << ")";
        }

        QVector3D const hand =
            (*hand_skin *
             Render::Humanoid::humanoid_bind_palette()[k_guard_shield_hand_bone])
                .column(3)
                .toVector3D();
        QVector3D const handle = board.map(QVector3D(0.0F, 0.0F, shield.handle_z));
        EXPECT_LT(hand.distanceToPoint(handle), 1.0e-4F)
            << shield.name << " " << c.clip << ": the shield left the hand";
      }
    }
  }
}

namespace {

auto closest_point_on_segment(const QVector3D& a,
                              const QVector3D& b,
                              const QVector3D& p) -> QVector3D {
  QVector3D const ab = b - a;
  float const t = std::clamp(QVector3D::dotProduct(p - a, ab) /
                                 std::max(ab.lengthSquared(), 1.0e-6F),
                             0.0F,
                             1.0F);
  return a + ab * t;
}

struct ShieldFacing {
  QVector3D front;
  float toward_holder{0.0F};
};

auto measure_shield_facing(const std::vector<QMatrix4x4>& palettes,
                           const QMatrix4x4& local_offset) -> ShieldFacing {
  constexpr auto k_pelvis =
      static_cast<std::size_t>(Render::Humanoid::HumanoidBone::Pelvis);
  constexpr auto k_neck =
      static_cast<std::size_t>(Render::Humanoid::HumanoidBone::Neck);
  QMatrix4x4 const bind_hand_inverse =
      Render::Humanoid::humanoid_bind_palette()[k_guard_shield_hand_bone].inverted();
  QMatrix4x4 const shield_to_model =
      palettes[k_guard_shield_hand_bone] * bind_hand_inverse * local_offset;
  QVector3D const centre = shield_to_model.column(3).toVector3D();
  QVector3D const torso =
      closest_point_on_segment(palettes[k_pelvis].column(3).toVector3D(),
                               palettes[k_neck].column(3).toVector3D(),
                               centre);
  ShieldFacing facing;
  facing.front = shield_to_model.mapVector(QVector3D(0.0F, 0.0F, 1.0F)).normalized();
  facing.toward_holder =
      QVector3D::dotProduct(facing.front, (torso - centre).normalized());
  return facing;
}

// Undo a clip's baked whole-body turn so a check reads in the body's own frame:
// rpg_sword_spin pirouettes the whole palette, which would otherwise make a knee
// bent over the toes or a shield raised at the threat look turned away.
void unturn_body(const Render::Creature::BakeClipDescriptor& clip,
                 std::uint32_t frame,
                 std::vector<QMatrix4x4>& palette) {
  float const phase =
      (!clip.loops && clip.frame_count > 1U)
          ? static_cast<float>(frame) / static_cast<float>(clip.frame_count - 1U)
          : static_cast<float>(frame) / static_cast<float>(clip.frame_count);
  float const degrees = Render::Humanoid::baked_body_turn_degrees(clip.name, phase);
  if (degrees == 0.0F) {
    return;
  }
  QMatrix4x4 undo;
  undo.rotate(-degrees, 0.0F, 1.0F, 0.0F);
  for (auto& bone : palette) {
    bone = undo * bone;
  }
}

auto sword_bearer_clip_frames()
    -> std::vector<std::pair<std::string_view, std::vector<QMatrix4x4>>> {
  auto const& recipe =
      Render::Humanoid::humanoid_bake_recipe(Render::Humanoid::BakeProfile::SwordReady);
  auto const never_played_with_a_shield = [](std::string_view clip) {
    // The string hand cannot carry a shield during bow locomotion.
    if (clip.ends_with("_bow")) {
      return true;
    }
    for (std::string_view const prefix : {"attack_spear",
                                          "rpg_spear",
                                          "hold_spear",
                                          "attack_bow",
                                          "rpg_bow",
                                          "hold_bow",
                                          "idle_bow",
                                          "riding_bow",
                                          "riding_spear",
                                          "archer_melee",
                                          "sling_throw",
                                          "construct_",
                                          "crew_",
                                          "resource_carry",
                                          "showcase_spear_throw",
                                          "showcase_front_flip",
                                          "showcase_handstand",
                                          "showcase_side_aerial",
                                          "dead_"}) {
      if (clip.starts_with(prefix)) {
        return true;
      }
    }
    return false;
  };
  std::vector<std::pair<std::string_view, std::vector<QMatrix4x4>>> out;
  if (recipe.bake_clip_frame == nullptr) {
    return out;
  }
  for (std::size_t clip = 0; clip < recipe.clips.size(); ++clip) {
    std::string_view const name = recipe.clips[clip].name;
    if (never_played_with_a_shield(name)) {
      continue;
    }
    std::uint32_t const frames = recipe.clips[clip].frame_count;
    std::uint32_t const last = name.starts_with("die_") ? 1U : frames;
    for (std::uint32_t frame = 0; frame < last;
         frame += std::max<std::uint32_t>(1U, frames / 8U)) {
      std::vector<QMatrix4x4> palettes;
      recipe.bake_clip_frame(clip, frame, palettes, nullptr);
      unturn_body(recipe.clips[clip], frame, palettes);
      if (palettes.size() > k_guard_shield_hand_bone) {
        out.emplace_back(name, std::move(palettes));
      }
    }
  }
  return out;
}

auto is_guard_clip(std::string_view clip) -> bool {
  return clip == "hold" || clip == "combat_ready" || clip == "react_block" ||
         clip.starts_with("guard") || clip.starts_with("testudo_") ||
         clip.starts_with("carthage_shield_wall_") ||
         clip.starts_with("attack_sword_") || clip.starts_with("rpg_sword_") ||
         clip == "riding_sword_strike";
}

} // namespace

TEST(HumanoidGuardShield, CarryAndStrikesKeepTheHandleInThePalmAndTheViewClear) {
  using namespace Render::Humanoid;
  constexpr auto k_head = static_cast<std::size_t>(HumanoidBone::Head);
  auto const eye = humanoid_face_layout().eye_centre;
  auto const sight = humanoid_face_point({0.0F, eye.y()}).position;
  auto const inverse_hand =
      humanoid_bind_palette()[k_guard_shield_hand_bone].inverted();
  auto const& recipe = humanoid_bake_recipe(BakeProfile::SwordReady);
  ASSERT_NE(recipe.bake_clip_frame, nullptr);
  auto const shields = issued_shields();
  std::vector<QMatrix4x4> palette;
  for (std::size_t i = 0; i < recipe.clips.size(); ++i) {
    auto const& clip = recipe.clips[i];
    std::string_view const name = clip.name;
    // The testudo has its own overhead poses. A personal block must leave
    // the attacker in sight, even at the peak of the impact.
    if (!(name == "idle" || name == "walk" || name == "run" || name == "combat_ready" ||
          name == "riding_idle" || name == "riding_charge" ||
          name == "riding_sword_strike" || name.starts_with("attack_sword_") ||
          name.starts_with("rpg_sword_") || name == "hold" ||
          name.starts_with("guard") || name.starts_with("react_"))) {
      continue;
    }
    for (std::uint32_t frame = 0; frame < clip.frame_count; ++frame) {
      recipe.bake_clip_frame(i, frame, palette, nullptr);
      unturn_body(clip, frame, palette);
      auto const& hand = palette.at(k_guard_shield_hand_bone);
      for (auto const& shield : shields) {
        SCOPED_TRACE(::testing::Message()
                     << shield.name << " " << name << " " << frame);
        auto const board = hand * inverse_hand * shield.attachment.local_offset;
        auto const handle = board.map(QVector3D(0.0F, 0.0F, shield.handle_z));
        EXPECT_LT(handle.distanceToPoint(hand.column(3).toVector3D()), 1.0e-4F);

        if (name == "react_block" || name == "hold" || name == "combat_ready" ||
            name.starts_with("guard")) {
          auto const top = board.map(QVector3D(0.0F, shield.half_height, 0.0F));
          EXPECT_LT(top.y(), palette.at(k_head).map(sight).y() - 0.05F);
        }

        // Intersect a forward ray between the eyes with the shield plane.
        auto const inverse = board.inverted();
        auto const eye_on_board = inverse.map(palette.at(k_head).map(sight));
        auto const forward = inverse.mapVector({0.0F, 0.0F, 1.0F});
        if (forward.z() <= 0.0F || eye_on_board.z() >= 0.0F) {
          continue;
        }
        auto const hit = eye_on_board - forward * (eye_on_board.z() / forward.z());
        if (shield.half_height == shield.half_width) {
          EXPECT_GT(hit.length(), shield.half_width);
        } else {
          EXPECT_TRUE(std::abs(hit.x()) > shield.half_width ||
                      std::abs(hit.y()) > shield.half_height);
        }
      }
    }
  }
}

TEST(HumanoidGuardShield, RaisingTheShieldMidStrideNeverFlipsTheWrist) {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  using Bone = Render::Humanoid::HumanoidBone;
  using State = AnimationStateId;
  CreaturePipeline const pipeline;
  auto const shields = issued_shields();
  auto const inverse_hand =
      Render::Humanoid::humanoid_bind_palette()[k_guard_shield_hand_bone].inverted();
  for (auto clip : {Animation::k_humanoid_hold_clip,
                    Animation::k_humanoid_testudo_front_clip,
                    Animation::k_humanoid_testudo_top_clip,
                    Animation::k_humanoid_testudo_left_clip,
                    Animation::k_humanoid_testudo_right_clip,
                    Animation::k_humanoid_testudo_rear_clip,
                    Animation::k_humanoid_carthage_shield_wall_front_clip,
                    Animation::k_humanoid_carthage_shield_wall_left_clip,
                    Animation::k_humanoid_carthage_shield_wall_right_clip}) {
    bool const wall = clip >= Animation::k_humanoid_carthage_shield_wall_first_clip;
    auto const& shield = shields[wall ? 1U : 0U];
    CreatureRenderRequest request{};
    request.archetype = ArchetypeRegistry::k_humanoid_base;
    request.creature_asset_id = k_humanoid_sword_asset;
    auto& guard = request.upper_body_overlay;
    guard.archetype = request.archetype;
    guard.mode = clip == Animation::k_humanoid_hold_clip
                     ? PlaybackLayerMode::ArmsOverlay
                     : PlaybackLayerMode::UpperBodyOverlay;
    guard.state = State::Hold;
    guard.clip_id = clip;
    for (auto movement : {State::Walk, State::Run}) {
      request.state = movement;
      for (float start : {0.0F, 0.25F, 0.5F, 0.75F}) {
        QVector3D previous_front;
        QVector3D previous_up;
        for (int i = 0; i <= 60; ++i) {
          SCOPED_TRACE(::testing::Message()
                       << shield.name << " clip " << clip << " movement "
                       << static_cast<int>(movement) << " start " << start << " frame "
                       << i);
          guard.weight = static_cast<float>(i) / 60.0F;
          request.phase = std::fmod(start + guard.weight, 1.0F);
          MotionProbeSubmitter sink;
          pipeline.submit_requests(std::span(&request, 1), sink);
          ASSERT_EQ(sink.bones.size(), Render::Humanoid::k_bone_count);
          auto const board = sink.bones[k_guard_shield_hand_bone] * inverse_hand *
                             shield.attachment.local_offset;
          auto const front = board.column(2).toVector3D().normalized();
          auto const up = board.column(1).toVector3D().normalized();
          if (i > 0) {
            EXPECT_GT(QVector3D::dotProduct(previous_front, front), 0.94F);
            EXPECT_GT(QVector3D::dotProduct(previous_up, up), 0.94F);
          }
          previous_front = front;
          previous_up = up;
          auto const head =
              sink.bones[static_cast<std::size_t>(Bone::Head)].column(3).toVector3D();
          EXPECT_GT(QVector3D::dotProduct(board.column(3).toVector3D() - head, front),
                    0.06F)
              << "the board swept through the helmet";
        }
      }
    }
  }
}

TEST(HumanoidGuardShield, ShieldFrontNeverFacesItsBearerInAnyState) {
  auto const clip_frames = sword_bearer_clip_frames();
  ASSERT_FALSE(clip_frames.empty());
  for (auto const& shield : issued_shields()) {
    for (auto const& [clip, palettes] : clip_frames) {
      auto const facing =
          measure_shield_facing(palettes, shield.attachment.local_offset);
      EXPECT_LT(facing.toward_holder, 0.0F)
          << shield.name << " " << clip << " painted face turned onto the bearer";
      if (!is_guard_clip(clip) &&
          (clip.starts_with("idle") || clip.starts_with("walk") ||
           clip.starts_with("run") || clip.starts_with("riding_"))) {
        EXPECT_LT(facing.front.x(), -0.5F)
            << shield.name << " " << clip << " carry faces out from the left flank";
      }
      if (is_guard_clip(clip) && !clip.starts_with("testudo_") &&
          !clip.starts_with("carthage_shield_wall_")) {
        EXPECT_GT(facing.front.z(), 0.4F)
            << shield.name << " " << clip << " a raised shield faces the threat";
      }
    }
  }
}

TEST(HumanoidPrepare, BuilderToolMatchesRetainedWorkRoleThroughTransitions) {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  using Role = Animation::HumanoidConstructionRole;
  EXPECT_GT(render_builder_submission_count(
                "troops/roman/builder", Game::Systems::NationID::RomanRepublic, true),
            0);
  EXPECT_GT(render_builder_submission_count(
                "troops/carthage/builder", Game::Systems::NationID::Carthage, true),
            0);

  for (std::string const nation : {"roman", "carthage"}) {
    std::string const prefix = "troops/" + nation + "/builder";
    ArchetypeVariantTable table;
    table.variant_trigger_pose = PoseIntent::Construct;
    table.variant_stride = 5;
    table.seed_variant_limit = 4;
    table.variant_is_seed_based = true;
    std::array<std::string, 5> const suffixes{"/construction_hammer",
                                              "/construction_saw",
                                              "/construction_chisel",
                                              "/construction_chisel",
                                              "/construction_sickle"};
    for (std::size_t i = 0; i < suffixes.size(); ++i) {
      table.archetype_for_variant[i] = find_archetype_id(prefix + suffixes[i]);
      ASSERT_NE(table.archetype_for_variant[i], k_invalid_archetype);
      table.state_for_variant[i] = AnimationStateId::AttackSword;
    }
    UnitVisualSpec spec;
    spec.archetype_id = find_archetype_id(prefix);
    spec.animation_manifest.variant_table = &table;
    auto const* base = ArchetypeRegistry::instance().get(spec.archetype_id);
    ASSERT_NE(base, nullptr);
    for (Role role :
         {Role::Hammer, Role::Saw, Role::Chisel, Role::KneelingChisel, Role::Reap}) {
      auto const expected =
          table.archetype_for_variant[Animation::humanoid_construction_variant_for_role(
              role)];
      auto const* tool = ArchetypeRegistry::instance().get(expected);
      ASSERT_NE(tool, nullptr);
      EXPECT_GT(tool->bake_attachment_count, base->bake_attachment_count);
      for (std::uint32_t seed = 0; seed < 16; ++seed) {
        Render::GL::HumanoidAnimationContext anim;
        anim.inputs.is_constructing = true;
        anim.construction_role = role;
        anim.construction_blend = 1.0F;
        auto selection = resolve_humanoid_animation_selection(spec, anim, seed);
        EXPECT_EQ(selection.resolved_archetype, expected);
        EXPECT_EQ(selection.clip_id,
                  Animation::humanoid_construction_clip_for_role(role));

        anim.inputs.is_constructing = false;
        anim.construction_blend = 0.5F;
        selection = resolve_humanoid_animation_selection(spec, anim, seed);
        EXPECT_EQ(selection.resolved_archetype, expected);
        EXPECT_GT(selection.full_body_blend.weight, 0.0F);
      }
    }
    Render::GL::HumanoidAnimationContext walking;
    walking.inputs.movement_state = Animation::MovementState::Walk;
    for (std::uint32_t seed = 0; seed < 16; ++seed) {
      auto const selection = resolve_humanoid_animation_selection(spec, walking, seed);
      EXPECT_EQ(
          selection.resolved_archetype,
          table.archetype_for_variant[Animation::seeded_visual_variant_index(seed, 4)]);
      EXPECT_NE(selection.state, AnimationStateId::AttackSword);
    }
  }
}

TEST(HumanoidPrepare, FellingAndQuarryingPutTheMatchingToolInTheHand) {
  using namespace Render::Creature;
  using namespace Render::Creature::Pipeline;
  using Job = Animation::HumanoidWorkJob;
  using Role = Animation::HumanoidConstructionRole;

  EXPECT_EQ(
      Animation::humanoid_construction_tool_variant_for_job(Job::Chop, Role::Hammer),
      Animation::k_humanoid_felling_axe_variant);
  EXPECT_EQ(Animation::humanoid_construction_tool_variant_for_job(Job::Quarry,
                                                                  Role::KneelingChisel),
            Animation::k_humanoid_quarry_pick_variant);
  EXPECT_EQ(
      Animation::humanoid_construction_tool_variant_for_job(Job::Butcher, Role::Hammer),
      Animation::humanoid_construction_variant_for_role(Role::Hammer))
      << "the sheep still gets the mallet";
  EXPECT_EQ(
      Animation::humanoid_construction_tool_variant_for_job(Job::Build, Role::Saw),
      Animation::humanoid_construction_variant_for_role(Role::Saw));

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  for (std::string const nation : {"roman", "carthage"}) {
    SCOPED_TRACE(nation);
    std::string const key = "troops/" + nation + "/builder";
    const auto* builder = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
        registry.get_preparer(registry.get_handle(key)));
    ASSERT_NE(builder, nullptr);
    const auto& spec = builder->visual_spec();
    const auto* table = spec.animation_manifest.variant_table;
    ASSERT_NE(table, nullptr);
    ASSERT_GT(table->variant_stride, Animation::k_humanoid_quarry_pick_variant);

    auto const axe = find_archetype_id(key + "/felling_axe");
    auto const pick = find_archetype_id(key + "/quarry_pick");
    ASSERT_NE(axe, k_invalid_archetype);
    ASSERT_NE(pick, k_invalid_archetype);
    EXPECT_EQ(table->archetype_for_variant[Animation::k_humanoid_felling_axe_variant],
              axe);
    EXPECT_EQ(table->archetype_for_variant[Animation::k_humanoid_quarry_pick_variant],
              pick);

    const auto* idle = ArchetypeRegistry::instance().get(spec.archetype_id);
    ASSERT_NE(idle, nullptr);
    for (auto const tool : {axe, pick}) {
      const auto* desc = ArchetypeRegistry::instance().get(tool);
      ASSERT_NE(desc, nullptr);
      EXPECT_EQ(desc->bake_attachment_count, idle->bake_attachment_count + 1);
      EXPECT_LE(desc->role_count, Render::RoleColorPalette::k_capacity + 1U)
          << "every role of the kit plus the tool must fit the palette";
    }

    for (std::uint32_t seed = 0; seed < 16; ++seed) {
      Render::GL::HumanoidAnimationContext anim;
      anim.inputs.is_constructing = true;
      anim.construction_blend = 1.0F;

      anim.inputs.construction_job = static_cast<std::uint8_t>(Job::Chop);
      anim.construction_role = Animation::humanoid_construction_role_for_job(Job::Chop);
      auto selection = resolve_humanoid_animation_selection(spec, anim, seed);
      EXPECT_EQ(selection.resolved_archetype, axe);
      EXPECT_EQ(selection.clip_id,
                Animation::humanoid_construction_clip_for_role(Role::Hammer))
          << "felling keeps the overhead swing";

      anim.inputs.construction_job = static_cast<std::uint8_t>(Job::Quarry);
      anim.construction_role =
          Animation::humanoid_construction_role_for_job(Job::Quarry);
      selection = resolve_humanoid_animation_selection(spec, anim, seed);
      EXPECT_EQ(selection.resolved_archetype, pick);
      EXPECT_EQ(selection.clip_id,
                Animation::humanoid_construction_clip_for_role(Role::KneelingChisel));

      anim.inputs.construction_job = static_cast<std::uint8_t>(Job::Butcher);
      anim.construction_role =
          Animation::humanoid_construction_role_for_job(Job::Butcher);
      selection = resolve_humanoid_animation_selection(spec, anim, seed);
      EXPECT_EQ(selection.resolved_archetype,
                table->archetype_for_variant
                    [Animation::humanoid_construction_variant_for_role(Role::Hammer)]);
    }
  }
}

TEST(HumanoidPrepare, WadingArmsFollowTheStrideInsteadOfWallClockTime) {
  using namespace Render::Creature::Pipeline;
  UnitVisualSpec spec{};
  spec.kind = CreatureKind::Humanoid;
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_wading = true;
  anim.inputs.wade_amount = 0.75F;
  anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  anim.gait.state = Render::GL::HumanoidMotionState::Walk;
  anim.gait.locomotion_presence = 1.0F;
  anim.gait.cycle_phase = 0.37F;
  anim.inputs.time = 30.0F;
  const auto first = resolve_humanoid_animation_selection(spec, anim, 1U);
  ASSERT_EQ(first.upper_body_overlay.clip_id, Animation::k_humanoid_wade_clip);
  EXPECT_FLOAT_EQ(first.upper_body_overlay.phase, anim.gait.cycle_phase);
  anim.inputs.time = 90.0F;
  const auto later = resolve_humanoid_animation_selection(spec, anim, 1U);
  EXPECT_FLOAT_EQ(later.upper_body_overlay.phase, first.upper_body_overlay.phase);
}

TEST(HumanoidPrepare, WadingCannotReplaceGuardOrScriptedJumpPoses) {
  using namespace Render::Creature::Pipeline;
  UnitVisualSpec spec{};
  spec.kind = CreatureKind::Humanoid;
  spec.archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;
  for (const bool moving : {false, true}) {
    for (int pose = 0; pose < 3; ++pose) {
      Render::GL::HumanoidAnimationContext anim{};
      if (moving) {
        anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
        anim.gait.state = Render::GL::HumanoidMotionState::Walk;
        anim.gait.locomotion_presence = 1.0F;
      }
      anim.inputs.is_guarding = pose == 0;
      anim.inputs.is_exiting_guard = pose == 1;
      if (pose == 2) {
        anim.ambient_idle_type = Render::GL::AmbientIdleType::Jump;
        anim.ambient_idle_phase = 0.5F;
        anim.ambient_idle_blend = 1.0F;
      }
      const auto dry = resolve_humanoid_animation_selection(spec, anim, 1U);
      anim.inputs.is_wading = true;
      anim.inputs.wade_amount = 1.0F;
      const auto wet = resolve_humanoid_animation_selection(spec, anim, 1U);
      EXPECT_NE(wet.upper_body_overlay.clip_id, Animation::k_humanoid_wade_clip);
      EXPECT_EQ(wet.clip_id, dry.clip_id);
      EXPECT_EQ(wet.upper_body_overlay.clip_id, dry.upper_body_overlay.clip_id);
      EXPECT_EQ(wet.full_body_blend.clip_id, dry.full_body_blend.clip_id);
    }
  }
}
