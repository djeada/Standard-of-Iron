#include <QJsonArray>
#include <QJsonObject>

#include <cstdint>
#include <gtest/gtest.h>

#include "core/component.h"
#include "core/entity.h"
#include "save/entity_codec.h"
#include "save/terrain_biome_codec.h"

namespace Engine::Core::EntityCodec {
namespace {

TEST(ComponentFieldsTest, MissingFieldsUseTheLegacyDefaultsAndOnlyPresentComponents) {
  StandaloneEntity unit;
  read_combat(&*unit, {{"attack", QJsonObject{}}, {"hold_mode", QJsonObject{}}});
  read_ability(&*unit, {{"healer", QJsonObject{{"target_affinity", "unknown"}}}});
  const auto* attack = unit->get_component<AttackComponent>();
  const auto* hold = unit->get_component<HoldModeComponent>();
  const auto* healer = unit->get_component<HealerComponent>();
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(hold, nullptr);
  ASSERT_NE(healer, nullptr);
  EXPECT_FLOAT_EQ(attack->cooldown, 0.0F);
  EXPECT_EQ(attack->current_mode, AttackComponent::CombatMode::Auto);
  EXPECT_TRUE(hold->active);
  EXPECT_EQ(healer->target_affinity, HealerComponent::TargetAffinity::LivingAllies);
  EXPECT_FALSE(unit->has_component<GuardModeComponent>());
}

TEST(ComponentFieldsTest, PreservesWideLegacyIdsAndStrictNumericIds) {
  StandaloneEntity unit;
  const auto legacy = QJsonObject{{"target_id", "9007199254740993"}};
  const auto numeric = QJsonObject{{"source_attacker_id", "9007199254740993"}};
  read_combat(&*unit, {{"attack_target", legacy}, {"hit_feedback", numeric}});
  QJsonObject saved;
  write_combat(&*unit, saved);
  EXPECT_EQ(saved["attack_target"].toObject()["target_id"].toInteger(),
            9007199254740993LL);
  EXPECT_EQ(saved["hit_feedback"].toObject()["source_attacker_id"].toInteger(), 0);
}

TEST(ComponentFieldsTest, StandalonePanicOverridesLegacyNestedDuration) {
  StandaloneEntity unit;
  const auto elephant = QJsonObject{{"is_panicked", true}, {"panic_duration", 3.0}};
  const auto panic = QJsonObject{{"duration", 1.5}};
  read_status(&*unit, {{"elephant", elephant}, {"elephant_panic", panic}});
  const auto* restored = unit->get_component<ElephantPanicComponent>();
  ASSERT_NE(restored, nullptr);
  EXPECT_FLOAT_EQ(restored->duration, 1.5F);
}

TEST(ComponentFieldsTest, RejectsInvalidRosterWithoutPublishingPartialState) {
  StandaloneEntity unit;
  const auto roster =
      QJsonObject{{"state", QJsonArray{2, 1, 0}}, {"alive", QJsonArray{1, 2}}};
  const auto components = QJsonObject{{"formation_roster", roster}};
  const auto saved = QJsonObject{{"checkpoint_components", components}};
  EXPECT_FALSE(read_checkpoint_components(*unit, saved));
  EXPECT_FALSE(unit->has_component<FormationRosterPresentationComponent>());
}

TEST(ComponentFieldsTest, SwingAndFormationRowsRoundTripInACheckpoint) {
  StandaloneEntity source;
  auto* body = source->add_component<CommanderBodyControlComponent>();
  body->steered_intent.swing_speed = 2.5F;
  body->steered_intent.blade_dir_z = 0.25F;
  body->steer_x = 0.5F;
  auto* formation = source->add_component<FormationPresentationComponent>();
  formation->soldiers.emplace_back().world_x = 123.0F;
  QJsonObject saved;
  write_checkpoint_components(*source, saved);
  const auto records = saved.value("checkpoint_components").toObject();
  const auto fields = records.value("commander_body").toArray();
  ASSERT_EQ(fields.size(), 21);
  EXPECT_EQ(fields.at(7).toDouble(), 2.5);
  EXPECT_EQ(fields.at(14).toDouble(), 0.25);
  EXPECT_EQ(fields.at(15).toDouble(), 0.5);
  StandaloneEntity restored;
  ASSERT_TRUE(read_checkpoint_components(*restored, saved));
  QJsonObject round_trip;
  write_checkpoint_components(*restored, round_trip);
  EXPECT_EQ(saved, round_trip);
}

TEST(ComponentFieldsTest, MissingBiomeChannelsResetOnlyTheSavedSubset) {
  Game::Map::BiomeSettings biome;
  const Game::Map::BiomeSettings defaults;
  biome.grass_primary.setY(12.0F);
  biome.irregularity_scale = 72.0F;
  const auto saved = QJsonObject{{"grassPrimaryR", 0.75}, {"heritage", 99}};
  TerrainCodec::read_biome({{"biome", saved}}, biome);
  EXPECT_FLOAT_EQ(biome.grass_primary.x(), 0.75F);
  EXPECT_FLOAT_EQ(biome.grass_primary.y(), defaults.grass_primary.y());
  EXPECT_FLOAT_EQ(biome.irregularity_scale, 72.0F);
  EXPECT_EQ(biome.heritage, Game::Map::Heritage::Punic);
}

} // namespace
} // namespace Engine::Core::EntityCodec
