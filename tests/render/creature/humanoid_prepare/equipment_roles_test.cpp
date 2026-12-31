#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>

#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/session/session_context.h"
#include "game/units/spawn_type.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/asset/humanoid_beard_mesh.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/humanoid_animation_state.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/runtime/frame_control.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/prepare.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/render_request.h"
#include "render/entity/registry.h"
#include "render/equipment/armor/arm_guards_renderer.h"
#include "render/equipment/armor/armor_heavy_carthage.h"
#include "render/equipment/armor/carthage_shoulder_cover.h"
#include "render/equipment/armor/cloak_renderer.h"
#include "render/equipment/armor/roman_armor.h"
#include "render/equipment/armor/roman_greaves.h"
#include "render/equipment/armor/roman_shoulder_cover.h"
#include "render/equipment/armor/tool_belt_renderer.h"
#include "render/equipment/armor/work_apron_renderer.h"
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
#include "render/frame/draw_context.h"
#include "render/frame/world_view.h"
#include "tests/render/creature/humanoid_prepare/prepare_test_support.h"

namespace {

using HumanoidTest::CountingSubmitter;
using HumanoidTest::find_archetype_id;
using HumanoidTest::render_runtime_mesh_count;
using HumanoidTest::test_runtime;

constexpr std::uint32_t k_roman_senator_role_count = 6;
constexpr std::uint32_t k_carthage_dark_mage_role_count = 7;
constexpr std::uint32_t k_civilian_pack_role_count = 3;
constexpr std::uint32_t k_roman_builder_tunic_role_count = 2;
constexpr std::uint32_t k_roman_civilian_mantle_role_count = 2;
constexpr std::uint32_t k_carthage_builder_headwrap_role_count = 1;
constexpr std::uint32_t k_carthage_builder_robes_role_count = 2;
constexpr std::uint32_t k_carthage_civilian_sash_role_count = 2;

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

} // namespace
