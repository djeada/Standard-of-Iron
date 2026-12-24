#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <gtest/gtest.h>
#include <limits>
#include <string_view>

#include "game/accessibility/motion_settings.h"
#include "game/core/component_core.h"
#include "game/core/component_presentation.h"
#include "game/core/entity.h"
#include "game/systems/nation_id.h"
#include "game/units/spawn_type.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/pipeline/creature_render_graph.h"
#include "render/entity/registry.h"
#include "render/geom/rigged_mesh.h"

using namespace Render::GL;

namespace {

struct RenderBounds {
  QVector3D min{std::numeric_limits<float>::max(),
                std::numeric_limits<float>::max(),
                std::numeric_limits<float>::max()};
  QVector3D max{std::numeric_limits<float>::lowest(),
                std::numeric_limits<float>::lowest(),
                std::numeric_limits<float>::lowest()};

  [[nodiscard]] auto height() const -> float { return max.y() - min.y(); }
  [[nodiscard]] auto depth() const -> float { return max.z() - min.z(); }
};

struct ProportionTolerance {
  float min_height_ratio{0.90F};
  float max_height_ratio{1.12F};
  float min_silhouette_ratio{0.85F};
  float max_silhouette_ratio{1.22F};
};

constexpr ProportionTolerance k_infantry_tolerance{};

constexpr ProportionTolerance k_support_tolerance{.min_height_ratio = 0.85F,
                                                  .max_height_ratio = 1.12F,
                                                  .min_silhouette_ratio = 0.80F,
                                                  .max_silhouette_ratio = 1.28F};

class BoundsSubmitter : public ISubmitter {
public:
  RenderBounds bounds;
  bool saw_geometry = false;

  void mesh(Mesh* mesh,
            const QMatrix4x4& model,
            const QVector3D&,
            Texture* = nullptr,
            float = 1.0F,
            int = 0) override {
    if (mesh == nullptr) {
      return;
    }

    for (const auto& vertex : mesh->get_vertices()) {
      QVector3D const local(vertex.position[0], vertex.position[1], vertex.position[2]);
      QVector3D const world = model.map(local);
      saw_geometry = true;
      bounds.min.setX(std::min(bounds.min.x(), world.x()));
      bounds.min.setY(std::min(bounds.min.y(), world.y()));
      bounds.min.setZ(std::min(bounds.min.z(), world.z()));
      bounds.max.setX(std::max(bounds.max.x(), world.x()));
      bounds.max.setY(std::max(bounds.max.y(), world.y()));
      bounds.max.setZ(std::max(bounds.max.z(), world.z()));
    }
  }

  void rigged(const RiggedCreatureCmd& cmd) override {
    if (cmd.bone_palette == nullptr) {
      return;
    }
    measure(cmd, cmd.mesh);
    measure(cmd, cmd.worn);
  }

  void measure(const RiggedCreatureCmd& cmd, const Render::GL::RiggedMesh* mesh) {
    if (mesh == nullptr) {
      return;
    }

    for (const auto& vertex : mesh->get_vertices()) {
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

      QVector3D const world = cmd.world.map(skinned_local.toVector3D());
      saw_geometry = true;
      bounds.min.setX(std::min(bounds.min.x(), world.x()));
      bounds.min.setY(std::min(bounds.min.y(), world.y()));
      bounds.min.setZ(std::min(bounds.min.z(), world.z()));
      bounds.max.setX(std::max(bounds.max.x(), world.x()));
      bounds.max.setY(std::max(bounds.max.y(), world.y()));
      bounds.max.setZ(std::max(bounds.max.z(), world.z()));
    }
  }

  void cylinder(
      const QVector3D&, const QVector3D&, float, const QVector3D&, float) override {}
  void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
  void selection_smoke(const QMatrix4x4&, const QVector3D&, float) override {}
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

auto render_single_soldier_bounds(std::string_view renderer_key,
                                  Game::Units::SpawnType spawn_type,
                                  Game::Systems::NationID nation_id,
                                  uint32_t seed) -> RenderBounds {
  EntityRendererRegistry registry;
  register_built_in_entity_renderers(registry);
  auto const renderer = registry.get(std::string(renderer_key));
  EXPECT_TRUE(static_cast<bool>(renderer));

  DrawContext ctx{};
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;
  ctx.has_seed_override = true;
  ctx.seed_override = seed;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  EXPECT_NE(unit, nullptr);
  unit->spawn_type = spawn_type;
  unit->nation_id = nation_id;
  ctx.entity = &entity;

  BoundsSubmitter submitter;
  renderer(ctx, submitter);
  EXPECT_TRUE(submitter.saw_geometry);
  return submitter.bounds;
}

void expect_close_overall_proportions(
    const RenderBounds& roman,
    const RenderBounds& carthage,
    const ProportionTolerance& tolerance = k_infantry_tolerance) {
  float const roman_height = roman.height();
  float const carthage_height = carthage.height();
  ASSERT_GT(roman_height, 0.0F);
  ASSERT_GT(carthage_height, 0.0F);
  ASSERT_GT(roman.depth(), 0.0F);
  ASSERT_GT(carthage.depth(), 0.0F);

  float const height_ratio = roman_height / carthage_height;
  EXPECT_GE(height_ratio, tolerance.min_height_ratio);
  EXPECT_LE(height_ratio, tolerance.max_height_ratio);

  float const roman_height_depth_ratio = roman_height / roman.depth();
  float const carthage_height_depth_ratio = carthage_height / carthage.depth();
  float const silhouette_ratio = roman_height_depth_ratio / carthage_height_depth_ratio;
  EXPECT_GE(silhouette_ratio, tolerance.min_silhouette_ratio);
  EXPECT_LE(silhouette_ratio, tolerance.max_silhouette_ratio);
}

} // namespace

TEST(InfantryProportionsTest, RomanAndCarthageArchersStayComparable) {
  auto const roman =
      render_single_soldier_bounds("troops/roman/archer",
                                   Game::Units::SpawnType::Archer,
                                   Game::Systems::NationID::RomanRepublic,
                                   1337U);
  auto const carthage = render_single_soldier_bounds("troops/carthage/archer",
                                                     Game::Units::SpawnType::Archer,
                                                     Game::Systems::NationID::Carthage,
                                                     1337U);

  expect_close_overall_proportions(roman, carthage, k_support_tolerance);
}

TEST(InfantryProportionsTest, RomanAndCarthageSpearmenStayComparable) {
  auto const roman =
      render_single_soldier_bounds("troops/roman/spearman",
                                   Game::Units::SpawnType::Spearman,
                                   Game::Systems::NationID::RomanRepublic,
                                   4242U);
  auto const carthage = render_single_soldier_bounds("troops/carthage/spearman",
                                                     Game::Units::SpawnType::Spearman,
                                                     Game::Systems::NationID::Carthage,
                                                     4242U);

  expect_close_overall_proportions(roman, carthage);
}

TEST(InfantryProportionsTest, RomanAndCarthageSwordsmenStayComparable) {
  auto const roman =
      render_single_soldier_bounds("troops/roman/swordsman",
                                   Game::Units::SpawnType::Swordsman,
                                   Game::Systems::NationID::RomanRepublic,
                                   9001U);
  auto const carthage = render_single_soldier_bounds("troops/carthage/swordsman",
                                                     Game::Units::SpawnType::Swordsman,
                                                     Game::Systems::NationID::Carthage,
                                                     9001U);

  expect_close_overall_proportions(roman, carthage);
}

TEST(InfantryProportionsTest, RomanAndCarthageHealersStayComparable) {
  auto const roman =
      render_single_soldier_bounds("troops/roman/healer",
                                   Game::Units::SpawnType::Healer,
                                   Game::Systems::NationID::RomanRepublic,
                                   777U);
  auto const carthage = render_single_soldier_bounds("troops/carthage/healer",
                                                     Game::Units::SpawnType::Healer,
                                                     Game::Systems::NationID::Carthage,
                                                     777U);

  expect_close_overall_proportions(roman, carthage, k_support_tolerance);
}

TEST(InfantryProportionsTest, VeteranPolishesMetalButPreservesTeamCloth) {
  EntityRendererRegistry registry;
  register_built_in_entity_renderers(registry);
  auto const* renderer =
      registry.get_preparer(registry.get_handle("troops/roman/swordsman"));
  ASSERT_NE(renderer, nullptr);

  Engine::Core::StandaloneEntity soldier(235);
  auto* unit = soldier.entity().add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  DrawContext ctx;
  ctx.entity = &soldier.entity();
  ctx.force_single_soldier = true;

  Render::Creature::Pipeline::CreaturePreparationResult basic;
  renderer->prepare(ctx, basic);
  unit->rank = 1;
  Render::Creature::Pipeline::CreaturePreparationResult veteran;
  renderer->prepare(ctx, veteran);

  ASSERT_FALSE(basic.bodies.requests().empty());
  ASSERT_FALSE(veteran.bodies.requests().empty());
  const auto& before = basic.bodies.requests().front().role_colors;
  const auto& after = veteran.bodies.requests().front().role_colors;
  ASSERT_NE(before, nullptr);
  ASSERT_NE(after, nullptr);
  constexpr auto metal = Render::Humanoid::k_humanoid_metal_role - 1U;
  ASSERT_GT(before->count, metal);
  ASSERT_GT(after->count, metal);
  EXPECT_EQ(before->colors[0], after->colors[0]);
  EXPECT_NE(before->colors[metal], after->colors[metal]);
  const auto ordinary = basic.bodies.requests().front().archetype;
  const auto decorated = veteran.bodies.requests().front().archetype;
  EXPECT_NE(ordinary, decorated);

  // The head and shoulder attachments arrive during the flare and then
  // match the cached, settled appearance used for a loaded veteran.
  auto* effect =
      soldier.entity().add_component<Engine::Core::ProductionCompletionComponent>();
  effect->style = Engine::Core::SpawnFlareStyle::Upgrade;
  Render::Creature::Pipeline::CreaturePreparationResult start;
  renderer->prepare(ctx, start);
  ASSERT_FALSE(start.bodies.requests().empty());
  EXPECT_EQ(start.bodies.requests().front().archetype,
            Game::Accessibility::MotionSettings::reduced_motion() ? decorated
                                                                  : ordinary);

  effect->remaining = 0.5F * effect->duration;
  Render::Creature::Pipeline::CreaturePreparationResult middle;
  renderer->prepare(ctx, middle);
  ASSERT_FALSE(middle.bodies.requests().empty());
  EXPECT_EQ(middle.bodies.requests().front().archetype, decorated);
}

TEST(InfantryProportionsTest, VeteranLoadoutsAttachMantleAndCrestToAnimatedRig) {
  EntityRendererRegistry registry;
  register_built_in_entity_renderers(registry);
  using Game::Systems::NationID;
  using Game::Units::SpawnType;
  using Render::Humanoid::HumanoidBone;
  for (auto const nation : {NationID::RomanRepublic, NationID::Carthage}) {
    for (auto const& [name, type] :
         {std::pair{"archer", SpawnType::Archer},
          std::pair{"swordsman", SpawnType::Swordsman},
          std::pair{"spearman", SpawnType::Spearman},
          std::pair{"horse_archer", SpawnType::HorseArcher},
          std::pair{"horse_spearman", SpawnType::HorseSpearman},
          std::pair{"horse_swordsman", SpawnType::MountedSwordsman}}) {
      const auto key =
          std::string(nation == NationID::RomanRepublic ? "troops/roman/"
                                                        : "troops/carthage/") +
          name;
      SCOPED_TRACE(key);
      const auto* renderer = registry.get_preparer(registry.get_handle(key));
      ASSERT_NE(renderer, nullptr);
      Engine::Core::StandaloneEntity actor(301);
      auto* unit = actor.entity().add_component<Engine::Core::UnitComponent>();
      unit->spawn_type = type;
      unit->nation_id = nation;
      unit->rank = 1;
      DrawContext ctx;
      ctx.entity = &actor.entity();
      ctx.force_single_soldier = true;

      Render::Creature::Pipeline::CreaturePreparationResult veteran;
      renderer->prepare(ctx, veteran);
      bool found = false;
      for (const auto& request : veteran.bodies.requests()) {
        const auto* desc =
            Render::Creature::ArchetypeRegistry::instance().get(request.archetype);
        ASSERT_NE(desc, nullptr);
        auto const parts = desc->attachments_view();
        if (parts.size() < 2U || !parts[parts.size() - 2U].drape.enabled) {
          continue;
        }
        auto const& mantle = parts[parts.size() - 2U];
        auto const& crest = parts.back();
        EXPECT_EQ(mantle.socket_bone_index,
                  static_cast<std::uint16_t>(HumanoidBone::Chest));
        EXPECT_EQ(crest.socket_bone_index,
                  static_cast<std::uint16_t>(HumanoidBone::Head));
        ASSERT_NE(crest.archetype, nullptr);
        BoundsSubmitter shape;
        for (const auto& draw : crest.archetype->lods.front().draws) {
          shape.mesh(draw.mesh, draw.local_model, {});
        }
        EXPECT_GT(shape.bounds.max.y(), 0.5F);
        found = true;
      }
      EXPECT_TRUE(found);
    }
  }
}

TEST(InfantryProportionsTest, RomanAndCarthagePhilosophersStayComparable) {
  auto const roman =
      render_single_soldier_bounds("troops/roman/philosopher",
                                   Game::Units::SpawnType::Philosopher,
                                   Game::Systems::NationID::RomanRepublic,
                                   777U);
  auto const carthage =
      render_single_soldier_bounds("troops/carthage/philosopher",
                                   Game::Units::SpawnType::Philosopher,
                                   Game::Systems::NationID::Carthage,
                                   777U);

  // The headwrap rises above the Roman laurel even with identical pose and
  // player colour. A shared mesh with two palettes cannot satisfy this.
  EXPECT_GT(carthage.height(), roman.height() + 0.04F);
  expect_close_overall_proportions(roman, carthage, k_support_tolerance);
}

TEST(InfantryProportionsTest, CommanderRenderersEmitGeometry) {
  struct CommanderRendererExpectation {
    std::string_view renderer_key;
    Game::Units::SpawnType spawn_type;
    Game::Systems::NationID nation_id;
    uint32_t seed;
  };

  constexpr std::array<CommanderRendererExpectation, 6> expectations{{
      {"troops/roman/commanders/fabius_maximus",
       Game::Units::SpawnType::RomanLegionOrganizer,
       Game::Systems::NationID::RomanRepublic,
       101U},
      {"troops/roman/commanders/scipio_africanus",
       Game::Units::SpawnType::RomanVeteranConsul,
       Game::Systems::NationID::RomanRepublic,
       202U},
      {"troops/roman/commanders/marcellus",
       Game::Units::SpawnType::RomanFieldCommander,
       Game::Systems::NationID::RomanRepublic,
       303U},
      {"troops/carthage/commanders/hanno_the_great",
       Game::Units::SpawnType::CarthageSpearCommander,
       Game::Systems::NationID::Carthage,
       404U},
      {"troops/carthage/commanders/hasdrubal_barca",
       Game::Units::SpawnType::CarthageBowCommander,
       Game::Systems::NationID::Carthage,
       505U},
      {"troops/carthage/commanders/hannibal_barca",
       Game::Units::SpawnType::CarthageSwordCommander,
       Game::Systems::NationID::Carthage,
       606U},
  }};

  for (const auto& expectation : expectations) {
    SCOPED_TRACE(std::string(expectation.renderer_key));
    const auto bounds = render_single_soldier_bounds(expectation.renderer_key,
                                                     expectation.spawn_type,
                                                     expectation.nation_id,
                                                     expectation.seed);
    EXPECT_GT(bounds.height(), 0.0F);
    EXPECT_GT(bounds.depth(), 0.0F);
  }
}

TEST(InfantryProportionsTest, PhilosophersUseDistinctRobesHeadwearAndHeldProps) {
  using Game::Systems::NationID;
  using Render::Humanoid::HumanoidBone;
  EntityRendererRegistry registry;
  register_built_in_entity_renderers(registry);
  constexpr std::array sockets{
      HumanoidBone::Chest, HumanoidBone::Head, HumanoidBone::HandL};
  std::array<const RenderArchetype*, sockets.size()> previous{};
  for (auto const nation : {NationID::RomanRepublic, NationID::Carthage}) {
    const auto* key = nation == NationID::RomanRepublic ? "troops/roman/philosopher"
                                                        : "troops/carthage/philosopher";
    SCOPED_TRACE(key);
    const auto* renderer = registry.get_preparer(registry.get_handle(key));
    ASSERT_NE(renderer, nullptr);
    Engine::Core::StandaloneEntity actor(301);
    auto* unit = actor.entity().add_component<Engine::Core::UnitComponent>();
    unit->spawn_type = Game::Units::SpawnType::Philosopher;
    unit->nation_id = nation;
    DrawContext ctx;
    ctx.entity = &actor.entity();
    ctx.force_single_soldier = true;

    Render::Creature::Pipeline::CreaturePreparationResult result;
    renderer->prepare(ctx, result);
    ASSERT_FALSE(result.bodies.requests().empty());
    const auto* desc = Render::Creature::ArchetypeRegistry::instance().get(
        result.bodies.requests().front().archetype);
    ASSERT_NE(desc, nullptr);
    const auto parts = desc->attachments_view();
    for (std::size_t i = 0; i < sockets.size(); ++i) {
      auto const part =
          std::ranges::find(parts,
                            static_cast<std::uint16_t>(sockets[i]),
                            &Render::Creature::StaticAttachmentSpec::socket_bone_index);
      ASSERT_NE(part, parts.end());
      ASSERT_NE(part->archetype, nullptr);
      EXPECT_NE(part->archetype, previous[i]);
      EXPECT_EQ(part->drape.enabled, sockets[i] == HumanoidBone::Chest);
      previous[i] = part->archetype;
    }
  }
}
