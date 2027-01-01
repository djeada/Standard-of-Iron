#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "core/component_economy.h"
#include "core/death_sequence.h"
#include "save/entity_codec.h"
#include "save/serialization.h"
#include "systems/nation_id.h"
#include "tests/core/serialization/fixture.h"
#include "tests/support/movement_test_access.h"
#include "units/spawn_type.h"
#include "units/troop_type.h"

namespace TestSupport::SerializationCases {

using namespace Engine::Core;

TEST(DragonBreathSaveTest, PreservesTheMarkedGroundAndBankAcrossReload) {
  StandaloneEntity dragon;
  auto* fire =
      dragon.entity().registry()->emplace<SpecialAttackComponent>(dragon->get_id());
  fire->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  fire->breath_target = QVector3D(1.25F, .75F, -5.F);
  fire->banking = true;
  QJsonObject saved;
  EntityCodec::write_ability(&dragon.entity(), saved);

  StandaloneEntity restored;
  EntityCodec::read_ability(&restored.entity(), saved);
  auto const* loaded =
      restored.entity().registry()->try_get<SpecialAttackComponent>(restored->get_id());
  ASSERT_NE(loaded, nullptr);
  ASSERT_TRUE(loaded->breath_target.has_value());
  EXPECT_EQ(*loaded->breath_target, *fire->breath_target);
  EXPECT_TRUE(loaded->banking);
}

TEST_F(SerializationTest, AttackComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* attack = original_entity->add_component<AttackComponent>();
  attack->range = 15.0F;
  attack->damage = 30;
  attack->cooldown = 2.5F;
  attack->melee_range = 3.0F;
  attack->melee_damage = 20;
  attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attack->current_mode = AttackComponent::CombatMode::Melee;
  attack->can_melee = true;
  attack->can_ranged = true;
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = 42;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<AttackComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->range, 15.0F);
  EXPECT_EQ(deserialized->damage, 30);
  EXPECT_FLOAT_EQ(deserialized->cooldown, 2.5F);
  EXPECT_FLOAT_EQ(deserialized->melee_range, 3.0F);
  EXPECT_EQ(deserialized->melee_damage, 20);
  EXPECT_EQ(deserialized->preferred_mode, AttackComponent::CombatMode::Ranged);
  EXPECT_EQ(deserialized->current_mode, AttackComponent::CombatMode::Melee);
  EXPECT_TRUE(deserialized->can_melee);
  EXPECT_TRUE(deserialized->can_ranged);
  EXPECT_TRUE(deserialized->in_melee_lock);
  EXPECT_EQ(deserialized->melee_lock_target_id, 42U);
}

TEST_F(SerializationTest, CommanderComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* commander = original_entity->add_component<CommanderComponent>();
  commander->commander_id = "carthage_sword_commander";
  commander->display_name = "Hannibal Barca";
  commander->strategic_identity = "Carthage's premier battlefield commander.";
  commander->passive_aura = "Hannibalic Offensive";
  commander->bonus_type = "attack_boost";
  commander->bonus_summary = "Nearby allied troops gain attack damage.";
  commander->rally_ability = "Supreme Rally";
  commander->death_consequence = "Nearby allied morale takes a heavy shock.";
  commander->bodyguard_count = 0;
  commander->aura_radius = 12.0F;
  commander->aura_morale_bonus = 8.0F;
  commander->aura_bonus_value = 0.28F;
  commander->rally_range = 10.0F;
  commander->rally_cooldown = 50.0F;
  commander->rally_morale_restore = 36.0F;
  commander->rally_cooldown_remaining = 17.5F;
  commander->rally_feedback_time = 0.75F;
  commander->death_shock_radius = 17.0F;
  commander->death_morale_shock = 34.0F;
  commander->aura_active = false;
  commander->wounded = true;
  commander->rally_requires_manual_trigger = true;
  commander->aura_ability_requested = true;
  commander->aura_ability_active = true;
  commander->aura_ability_duration = 11.0F;
  commander->aura_ability_remaining = 4.5F;
  commander->aura_ability_cooldown = 42.0F;
  commander->aura_ability_cooldown_remaining = 7.0F;
  commander->aura_affinity_spawn_type = Game::Units::SpawnType::Swordsman;
  commander->flag_rally_cost = 2.5F;
  commander->flag_rally_pending_x = 14.0F;
  commander->flag_rally_pending_z = -6.0F;
  commander->flag_rally_animation_timer = 1.25F;
  commander->flag_rally_in_progress = true;
  commander->flag_rally_at_position = true;
  commander->flag_rally_flag_x = 18.0F;
  commander->flag_rally_flag_z = -9.0F;
  commander->flag_rally_flag_active = true;
  commander->flag_rally_issue_commands = true;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<CommanderComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->commander_id, commander->commander_id);
  EXPECT_EQ(deserialized->display_name, commander->display_name);
  EXPECT_EQ(deserialized->strategic_identity, commander->strategic_identity);
  EXPECT_EQ(deserialized->passive_aura, commander->passive_aura);
  EXPECT_EQ(deserialized->bonus_type, commander->bonus_type);
  EXPECT_EQ(deserialized->bonus_summary, commander->bonus_summary);
  EXPECT_EQ(deserialized->rally_ability, commander->rally_ability);
  EXPECT_EQ(deserialized->death_consequence, commander->death_consequence);
  EXPECT_EQ(deserialized->bodyguard_count, commander->bodyguard_count);
  EXPECT_FLOAT_EQ(deserialized->aura_radius, commander->aura_radius);
  EXPECT_FLOAT_EQ(deserialized->aura_morale_bonus, commander->aura_morale_bonus);
  EXPECT_FLOAT_EQ(deserialized->aura_bonus_value, commander->aura_bonus_value);
  EXPECT_FLOAT_EQ(deserialized->rally_range, commander->rally_range);
  EXPECT_FLOAT_EQ(deserialized->rally_cooldown, commander->rally_cooldown);
  EXPECT_FLOAT_EQ(deserialized->rally_morale_restore, commander->rally_morale_restore);
  EXPECT_FLOAT_EQ(deserialized->rally_cooldown_remaining,
                  commander->rally_cooldown_remaining);
  EXPECT_FLOAT_EQ(deserialized->rally_feedback_time, commander->rally_feedback_time);
  EXPECT_FLOAT_EQ(deserialized->death_shock_radius, commander->death_shock_radius);
  EXPECT_FLOAT_EQ(deserialized->death_morale_shock, commander->death_morale_shock);
  EXPECT_FALSE(deserialized->aura_active);
  EXPECT_TRUE(deserialized->wounded);
  EXPECT_TRUE(deserialized->rally_requires_manual_trigger);
  EXPECT_TRUE(deserialized->aura_ability_requested);
  EXPECT_TRUE(deserialized->aura_ability_active);
  EXPECT_FLOAT_EQ(deserialized->aura_ability_duration,
                  commander->aura_ability_duration);
  EXPECT_FLOAT_EQ(deserialized->aura_ability_remaining,
                  commander->aura_ability_remaining);
  EXPECT_FLOAT_EQ(deserialized->aura_ability_cooldown,
                  commander->aura_ability_cooldown);
  EXPECT_FLOAT_EQ(deserialized->aura_ability_cooldown_remaining,
                  commander->aura_ability_cooldown_remaining);
  EXPECT_EQ(deserialized->aura_affinity_spawn_type,
            commander->aura_affinity_spawn_type);
  EXPECT_FLOAT_EQ(deserialized->flag_rally_cost, commander->flag_rally_cost);
  EXPECT_FLOAT_EQ(deserialized->flag_rally_pending_x, commander->flag_rally_pending_x);
  EXPECT_FLOAT_EQ(deserialized->flag_rally_pending_z, commander->flag_rally_pending_z);
  EXPECT_FLOAT_EQ(deserialized->flag_rally_animation_timer,
                  commander->flag_rally_animation_timer);
  EXPECT_TRUE(deserialized->flag_rally_in_progress);
  EXPECT_TRUE(deserialized->flag_rally_at_position);
  EXPECT_FLOAT_EQ(deserialized->flag_rally_flag_x, commander->flag_rally_flag_x);
  EXPECT_FLOAT_EQ(deserialized->flag_rally_flag_z, commander->flag_rally_flag_z);
  EXPECT_TRUE(deserialized->flag_rally_flag_active);
  EXPECT_TRUE(deserialized->flag_rally_issue_commands);
}

TEST_F(SerializationTest, MoraleComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* morale = original_entity->add_component<MoraleComponent>();
  morale->morale = 18.0F;
  morale->commander_aura_bonus = 7.5F;
  morale->shock_timer = 3.25F;
  morale->wavering = false;
  morale->routing = true;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<MoraleComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->morale, morale->morale);
  EXPECT_FLOAT_EQ(deserialized->commander_aura_bonus, morale->commander_aura_bonus);
  EXPECT_FLOAT_EQ(deserialized->shock_timer, morale->shock_timer);
  EXPECT_FALSE(deserialized->wavering);
  EXPECT_TRUE(deserialized->routing);
}

TEST_F(SerializationTest, UndeadComponentSerialization) {
  auto* entity = world->create_entity();
  auto* undead = entity->add_component<UndeadComponent>();

  undead->morale_immune = true;
  undead->fire_damage_multiplier = 1.75F;
  undead->priest_damage_multiplier = 1.55F;
  undead->cavalry_charge_damage_multiplier = 1.35F;
  undead->counts_for_economy = false;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("undead"));
  QJsonObject undead_obj = json["undead"].toObject();

  EXPECT_TRUE(undead_obj["morale_immune"].toBool());
  EXPECT_FLOAT_EQ(undead_obj["fire_damage_multiplier"].toDouble(), 1.75);
  EXPECT_FLOAT_EQ(undead_obj["priest_damage_multiplier"].toDouble(), 1.55);
  EXPECT_FLOAT_EQ(undead_obj["cavalry_charge_damage_multiplier"].toDouble(), 1.35);
  EXPECT_FALSE(undead_obj["counts_for_economy"].toBool());
}

TEST_F(SerializationTest, UndeadComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* undead = original_entity->add_component<UndeadComponent>();
  undead->morale_immune = false;
  undead->fire_damage_multiplier = 1.6F;
  undead->priest_damage_multiplier = 1.45F;
  undead->cavalry_charge_damage_multiplier = 1.3F;
  undead->counts_for_economy = true;
  undead->raising_target = 17;
  undead->next_raising_at = 21.5F;
  undead->bridge_rush.remaining = 8.25F;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<UndeadComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FALSE(deserialized->morale_immune);
  EXPECT_FLOAT_EQ(deserialized->fire_damage_multiplier, 1.6F);
  EXPECT_FLOAT_EQ(deserialized->priest_damage_multiplier, 1.45F);
  EXPECT_FLOAT_EQ(deserialized->cavalry_charge_damage_multiplier, 1.3F);
  EXPECT_TRUE(deserialized->counts_for_economy);
  EXPECT_EQ(deserialized->raising_target, 17U);
  EXPECT_FLOAT_EQ(deserialized->next_raising_at, 21.5F);
  EXPECT_FLOAT_EQ(deserialized->bridge_rush.remaining, 8.25F);
  EXPECT_TRUE(deserialized->bridge_rush.winding_up());
}

TEST_F(SerializationTest, AttackTargetComponentSerialization) {
  auto* entity = world->create_entity();
  auto* attack_target = entity->add_component<AttackTargetComponent>();

  attack_target->target_id = 42;
  attack_target->should_chase = true;
  attack_target->is_player_command = true;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("attack_target"));
  QJsonObject attack_target_obj = json["attack_target"].toObject();

  EXPECT_EQ(attack_target_obj["target_id"].toVariant().toULongLong(), 42ULL);
  EXPECT_TRUE(attack_target_obj["should_chase"].toBool());
  EXPECT_TRUE(attack_target_obj["is_player_command"].toBool());
}

TEST_F(SerializationTest, AttackTargetComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* attack_target = original_entity->add_component<AttackTargetComponent>();
  attack_target->target_id = 123;
  attack_target->should_chase = false;
  attack_target->is_player_command = true;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<AttackTargetComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->target_id, 123U);
  EXPECT_FALSE(deserialized->should_chase);
  EXPECT_TRUE(deserialized->is_player_command);
}

TEST_F(SerializationTest, HealerComponentSerialization) {
  auto* entity = world->create_entity();
  auto* healer = entity->add_component<HealerComponent>();

  healer->healing_range = 12.0F;
  healer->healing_amount = 10;
  healer->healing_cooldown = 3.0F;
  healer->time_since_last_heal = 1.0F;
  healer->target_affinity = HealerComponent::TargetAffinity::UndeadAllies;
  healer->suppress_attack_while_healing = false;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("healer"));
  QJsonObject healer_obj = json["healer"].toObject();

  EXPECT_FLOAT_EQ(healer_obj["healing_range"].toDouble(), 12.0);
  EXPECT_EQ(healer_obj["healing_amount"].toInt(), 10);
  EXPECT_FLOAT_EQ(healer_obj["healing_cooldown"].toDouble(), 3.0);
  EXPECT_FLOAT_EQ(healer_obj["time_since_last_heal"].toDouble(), 1.0);
  EXPECT_EQ(healer_obj["target_affinity"].toString(), QString("undead_allies"));
  EXPECT_FALSE(healer_obj["suppress_attack_while_healing"].toBool());
}

TEST_F(SerializationTest, HealerComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* healer = original_entity->add_component<HealerComponent>();
  healer->healing_range = 15.0F;
  healer->healing_amount = 8;
  healer->healing_cooldown = 4.0F;
  healer->time_since_last_heal = 2.0F;
  healer->target_affinity = HealerComponent::TargetAffinity::UndeadAllies;
  healer->suppress_attack_while_healing = false;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<HealerComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->healing_range, 15.0F);
  EXPECT_EQ(deserialized->healing_amount, 8);
  EXPECT_FLOAT_EQ(deserialized->healing_cooldown, 4.0F);
  EXPECT_FLOAT_EQ(deserialized->time_since_last_heal, 2.0F);
  EXPECT_EQ(deserialized->target_affinity,
            HealerComponent::TargetAffinity::UndeadAllies);
  EXPECT_FALSE(deserialized->suppress_attack_while_healing);
}

TEST_F(SerializationTest, CursedStatusComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* cursed = original_entity->add_component<CursedStatusComponent>();
  cursed->morale_penalty_per_hit = 12.0F;
  cursed->duration = 9.0F;
  cursed->remaining_duration = 4.5F;
  cursed->stacks = 3;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<CursedStatusComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->morale_penalty_per_hit, 12.0F);
  EXPECT_FLOAT_EQ(deserialized->duration, 9.0F);
  EXPECT_FLOAT_EQ(deserialized->remaining_duration, 4.5F);
  EXPECT_EQ(deserialized->stacks, 3);
}

TEST_F(SerializationTest, BurningStatusComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* burning = original_entity->add_component<BurningStatusComponent>();
  burning->duration = 3.0F;
  burning->remaining_duration = 1.25F;
  burning->ignition_elapsed = 0.6F;
  burning->tick_interval = 0.4F;
  burning->tick_accumulator = 0.15F;
  burning->damage_per_tick = 4;
  burning->attacker_id = 42;
  burning->fire_bonus_multiplier = 1.8F;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<BurningStatusComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->duration, 3.0F);
  EXPECT_FLOAT_EQ(deserialized->remaining_duration, 1.25F);
  EXPECT_FLOAT_EQ(deserialized->ignition_elapsed, 0.6F);
  EXPECT_FLOAT_EQ(deserialized->tick_interval, 0.4F);
  EXPECT_FLOAT_EQ(deserialized->tick_accumulator, 0.15F);
  EXPECT_EQ(deserialized->damage_per_tick, 4);
  EXPECT_EQ(deserialized->attacker_id, 42U);
  EXPECT_FLOAT_EQ(deserialized->fire_bonus_multiplier, 1.8F);
}

TEST_F(SerializationTest, StructureFireComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* fire = original_entity->add_component<StructureFireComponent>();
  fire->ignition_progress = 140.0F;
  fire->ignition_threshold = 160.0F;
  fire->duration = 7.0F;
  fire->remaining_duration = 4.25F;
  fire->ignition_elapsed = 2.75F;
  fire->tick_interval = 0.75F;
  fire->tick_accumulator = 0.4F;
  fire->damage_per_tick = 8;
  fire->attacker_id = 77;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<StructureFireComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->ignition_progress, 140.0F);
  EXPECT_FLOAT_EQ(deserialized->ignition_threshold, 160.0F);
  EXPECT_FLOAT_EQ(deserialized->duration, 7.0F);
  EXPECT_FLOAT_EQ(deserialized->remaining_duration, 4.25F);
  EXPECT_FLOAT_EQ(deserialized->ignition_elapsed, 2.75F);
  EXPECT_FLOAT_EQ(deserialized->tick_interval, 0.75F);
  EXPECT_FLOAT_EQ(deserialized->tick_accumulator, 0.4F);
  EXPECT_EQ(deserialized->damage_per_tick, 8);
  EXPECT_EQ(deserialized->attacker_id, 77U);
  EXPECT_TRUE(deserialized->is_burning());
}

TEST_F(SerializationTest, SpecialAttackComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* special_attack = original_entity->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  special_attack->use_projectile_system = true;
  special_attack->friendly_fire = true;
  special_attack->splash_radius = 2.5F;
  special_attack->splash_damage_multiplier = 0.75F;
  special_attack->bonus_damage_multiplier_vs_fire_vulnerable = 1.8F;
  special_attack->cursed_duration = 6.0F;
  special_attack->cursed_morale_penalty_per_hit = 8.0F;
  special_attack->cursed_stacks_per_hit = 2;
  special_attack->fire_patch_duration = 4.0F;
  special_attack->fire_patch_radius = 1.9F;
  special_attack->burn_duration = 1.5F;
  special_attack->burn_tick_interval = 0.5F;
  special_attack->burn_damage_per_tick = 2;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<SpecialAttackComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->projectile_kind, Game::Systems::ProjectileKind::Fireball);
  EXPECT_TRUE(deserialized->use_projectile_system);
  EXPECT_TRUE(deserialized->friendly_fire);
  EXPECT_FLOAT_EQ(deserialized->splash_radius, 2.5F);
  EXPECT_FLOAT_EQ(deserialized->splash_damage_multiplier, 0.75F);
  EXPECT_FLOAT_EQ(deserialized->bonus_damage_multiplier_vs_fire_vulnerable, 1.8F);
  EXPECT_FLOAT_EQ(deserialized->cursed_duration, 6.0F);
  EXPECT_FLOAT_EQ(deserialized->cursed_morale_penalty_per_hit, 8.0F);
  EXPECT_EQ(deserialized->cursed_stacks_per_hit, 2);
  EXPECT_FLOAT_EQ(deserialized->fire_patch_duration, 4.0F);
  EXPECT_FLOAT_EQ(deserialized->fire_patch_radius, 1.9F);
  EXPECT_FLOAT_EQ(deserialized->burn_duration, 1.5F);
  EXPECT_FLOAT_EQ(deserialized->burn_tick_interval, 0.5F);
  EXPECT_EQ(deserialized->burn_damage_per_tick, 2);
}

TEST_F(SerializationTest, FirePatchComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* fire_patch = original_entity->add_component<FirePatchComponent>();
  fire_patch->radius = 2.2F;
  fire_patch->duration = 4.0F;
  fire_patch->remaining_duration = 2.7F;
  fire_patch->burn_duration = 1.5F;
  fire_patch->burn_tick_interval = 0.3F;
  fire_patch->burn_damage_per_tick = 3;
  fire_patch->attacker_owner_id = 2;
  fire_patch->attacker_id = 17;
  fire_patch->friendly_fire = true;
  fire_patch->fire_bonus_multiplier = 1.6F;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<FirePatchComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_FLOAT_EQ(deserialized->radius, 2.2F);
  EXPECT_FLOAT_EQ(deserialized->duration, 4.0F);
  EXPECT_FLOAT_EQ(deserialized->remaining_duration, 2.7F);
  EXPECT_FLOAT_EQ(deserialized->burn_duration, 1.5F);
  EXPECT_FLOAT_EQ(deserialized->burn_tick_interval, 0.3F);
  EXPECT_EQ(deserialized->burn_damage_per_tick, 3);
  EXPECT_EQ(deserialized->attacker_owner_id, 2);
  EXPECT_EQ(deserialized->attacker_id, 17U);
  EXPECT_TRUE(deserialized->friendly_fire);
  EXPECT_FLOAT_EQ(deserialized->fire_bonus_multiplier, 1.6F);
}

TEST_F(SerializationTest, CatapultLoadingComponentSerialization) {
  auto* entity = world->create_entity();
  auto* catapult = entity->add_component<CatapultLoadingComponent>();

  catapult->state = CatapultLoadingComponent::LoadingState::Loading;
  catapult->loading_time = 1.0F;
  catapult->loading_duration = 3.0F;
  catapult->firing_time = 0.0F;
  catapult->firing_duration = 1.0F;
  catapult->target_id = 42;
  catapult->target_locked_x = 100.0F;
  catapult->target_locked_y = 50.0F;
  catapult->target_locked_z = 200.0F;
  catapult->target_position_locked = true;

  QJsonObject json = Serialization::serialize_entity(entity);

  ASSERT_TRUE(json.contains("catapult_loading"));
  QJsonObject catapult_obj = json["catapult_loading"].toObject();

  EXPECT_EQ(catapult_obj["state"].toInt(),
            static_cast<int>(CatapultLoadingComponent::LoadingState::Loading));
  EXPECT_FLOAT_EQ(catapult_obj["loading_time"].toDouble(), 1.0);
  EXPECT_FLOAT_EQ(catapult_obj["loading_duration"].toDouble(), 3.0);
  EXPECT_FLOAT_EQ(catapult_obj["firing_time"].toDouble(), 0.0);
  EXPECT_FLOAT_EQ(catapult_obj["firing_duration"].toDouble(), 1.0);
  EXPECT_EQ(catapult_obj["target_id"].toVariant().toULongLong(), 42ULL);
  EXPECT_FLOAT_EQ(catapult_obj["target_locked_x"].toDouble(), 100.0);
  EXPECT_FLOAT_EQ(catapult_obj["target_locked_y"].toDouble(), 50.0);
  EXPECT_FLOAT_EQ(catapult_obj["target_locked_z"].toDouble(), 200.0);
  EXPECT_TRUE(catapult_obj["target_position_locked"].toBool());
}

TEST_F(SerializationTest, CatapultLoadingComponentRoundTrip) {
  auto* original_entity = world->create_entity();
  auto* catapult = original_entity->add_component<CatapultLoadingComponent>();
  catapult->state = CatapultLoadingComponent::LoadingState::ReadyToFire;
  catapult->loading_time = 2.0F;
  catapult->loading_duration = 4.0F;
  catapult->firing_time = 0.25F;
  catapult->firing_duration = 0.75F;
  catapult->target_id = 99;
  catapult->target_locked_x = 150.0F;
  catapult->target_locked_y = 75.0F;
  catapult->target_locked_z = 250.0F;
  catapult->target_position_locked = false;
  catapult->loaded_projectile_kind = Game::Systems::ProjectileKind::FlamingStone;

  QJsonObject const json = Serialization::serialize_entity(original_entity);

  auto* new_entity = world->create_entity();
  Serialization::deserialize_entity(new_entity, json);

  auto* deserialized = new_entity->get_component<CatapultLoadingComponent>();
  ASSERT_NE(deserialized, nullptr);
  EXPECT_EQ(deserialized->state, CatapultLoadingComponent::LoadingState::ReadyToFire);
  EXPECT_FLOAT_EQ(deserialized->loading_time, 2.0F);
  EXPECT_FLOAT_EQ(deserialized->loading_duration, 4.0F);
  EXPECT_FLOAT_EQ(deserialized->firing_time, 0.25F);
  EXPECT_FLOAT_EQ(deserialized->firing_duration, 0.75F);
  EXPECT_EQ(deserialized->target_id, 99U);
  EXPECT_FLOAT_EQ(deserialized->target_locked_x, 150.0F);
  EXPECT_FLOAT_EQ(deserialized->target_locked_y, 75.0F);
  EXPECT_FLOAT_EQ(deserialized->target_locked_z, 250.0F);
  EXPECT_FALSE(deserialized->target_position_locked);
  EXPECT_EQ(deserialized->loaded_projectile_kind,
            Game::Systems::ProjectileKind::FlamingStone);
}

TEST_F(SerializationTest, CombatStatePreserved) {

  auto* attacker = world->create_entity();
  auto* defender = world->create_entity();
  auto attacker_id = attacker->get_id();
  auto defender_id = defender->get_id();

  auto* attacker_transform = attacker->add_component<TransformComponent>();
  attacker_transform->position.x = 10.0F;
  attacker_transform->position.z = 10.0F;

  auto* attacker_unit = attacker->add_component<UnitComponent>();
  attacker_unit->owner_id = 1;
  attacker_unit->health = 90;

  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->damage = 25;
  attacker_attack->range = 15.0F;
  attacker_attack->current_mode = AttackComponent::CombatMode::Melee;
  attacker_attack->in_melee_lock = true;
  attacker_attack->melee_lock_target_id = defender_id;

  auto* attacker_target = attacker->add_component<AttackTargetComponent>();
  attacker_target->target_id = defender_id;
  attacker_target->should_chase = true;

  auto* defender_transform = defender->add_component<TransformComponent>();
  defender_transform->position.x = 12.0F;
  defender_transform->position.z = 12.0F;

  auto* defender_unit = defender->add_component<UnitComponent>();
  defender_unit->owner_id = 2;
  defender_unit->health = 60;

  auto* defender_attack = defender->add_component<AttackComponent>();
  defender_attack->damage = 20;
  defender_attack->in_melee_lock = true;
  defender_attack->melee_lock_target_id = attacker_id;

  QJsonDocument const doc = Serialization::serialize_world(world.get());
  auto restored_world = std::make_unique<World>();
  Serialization::deserialize_world(restored_world.get(), doc);

  auto* restored_attacker = restored_world->get_entity(attacker_id);
  auto* restored_defender = restored_world->get_entity(defender_id);
  ASSERT_NE(restored_attacker, nullptr);
  ASSERT_NE(restored_defender, nullptr);

  auto* restored_attacker_attack = restored_attacker->get_component<AttackComponent>();
  ASSERT_NE(restored_attacker_attack, nullptr);
  EXPECT_TRUE(restored_attacker_attack->in_melee_lock);
  EXPECT_EQ(restored_attacker_attack->melee_lock_target_id, defender_id);
  EXPECT_EQ(restored_attacker_attack->current_mode, AttackComponent::CombatMode::Melee);

  auto* restored_attacker_target =
      restored_attacker->get_component<AttackTargetComponent>();
  ASSERT_NE(restored_attacker_target, nullptr);
  EXPECT_EQ(restored_attacker_target->target_id, defender_id);
  EXPECT_TRUE(restored_attacker_target->should_chase);

  auto* restored_defender_attack = restored_defender->get_component<AttackComponent>();
  ASSERT_NE(restored_defender_attack, nullptr);
  EXPECT_TRUE(restored_defender_attack->in_melee_lock);
  EXPECT_EQ(restored_defender_attack->melee_lock_target_id, attacker_id);

  auto* restored_attacker_unit = restored_attacker->get_component<UnitComponent>();
  auto* restored_defender_unit = restored_defender->get_component<UnitComponent>();
  EXPECT_EQ(restored_attacker_unit->health, 90);
  EXPECT_EQ(restored_defender_unit->health, 60);
}

} // namespace TestSupport::SerializationCases
