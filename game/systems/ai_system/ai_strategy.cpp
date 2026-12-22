#include "ai_strategy.h"

#include <algorithm>
#include <cmath>

#include "ai_doctrine_catalog.h"

namespace Game::Systems::AI {

namespace {

void clamp_style_targets(AIStrategyConfig& config) {
  int const min_builder_count =
      (config.strategy == AIStrategy::SepulcherDefense) ? 0 : 1;
  int const min_home_target = (config.strategy == AIStrategy::SepulcherDefense) ? 0 : 2;
  int const min_barracks_count =
      (config.strategy == AIStrategy::SepulcherDefense) ? 0 : 1;
  config.target_builder_count =
      std::clamp(config.target_builder_count, min_builder_count, 14);
  config.base_home_target = std::clamp(config.base_home_target, min_home_target, 18);
  config.desired_barracks_count =
      std::clamp(config.desired_barracks_count, min_barracks_count, 6);
  config.desired_defense_tower_count =
      std::clamp(config.desired_defense_tower_count, 0, 10);
  config.desired_wall_segment_count =
      std::clamp(config.desired_wall_segment_count, 0, 12);
  config.desired_catapult_count = std::clamp(config.desired_catapult_count, 0, 5);
  config.desired_assembly_size = std::clamp(config.desired_assembly_size, 2, 12);
  config.reactive_attack_size = std::clamp(config.reactive_attack_size, 1, 12);
  config.proactive_attack_size = std::clamp(config.proactive_attack_size, 2, 14);
  config.reserve_units = std::clamp(config.reserve_units, 0, 6);
  config.harass_units = std::clamp(config.harass_units, 0, 4);
  config.desired_outpost_barracks_count =
      std::clamp(config.desired_outpost_barracks_count, 0, 2);
  config.outpost_home_target = std::clamp(config.outpost_home_target, 0, 2);
  config.assembly_radius = std::clamp(config.assembly_radius, 6.0F, 20.0F);
  config.gather_spacing = std::clamp(config.gather_spacing, 1.0F, 3.0F);
  config.attack_formation_spacing =
      std::clamp(config.attack_formation_spacing, 1.2F, 4.0F);
  config.scouting_distance = std::clamp(config.scouting_distance, 20.0F, 120.0F);
  config.reserve_hold_radius = std::clamp(config.reserve_hold_radius, 4.0F, 18.0F);
  config.expansion_site_distance =
      std::clamp(config.expansion_site_distance, 18.0F, 40.0F);
  config.proactive_attack_size =
      std::max(config.proactive_attack_size, config.reactive_attack_size);
  config.local_response_radius = std::clamp(config.local_response_radius, 0.0F, 60.0F);
  config.max_local_responders = std::clamp(config.max_local_responders, 0, 24);
  config.aggression_modifier = std::clamp(config.aggression_modifier, 0.3F, 3.0F);
  config.defense_modifier = std::clamp(config.defense_modifier, 0.3F, 3.0F);
  config.retreat_threshold = std::clamp(config.retreat_threshold, 0.05F, 0.60F);
  config.harassment_range = std::clamp(config.harassment_range, 0.0F, 100.0F);
  config.min_attack_force = std::clamp(config.min_attack_force, 0.70F, 2.00F);
}

auto base_config_for(AIStrategy strategy) -> AIStrategyConfig {
  AIStrategyConfig config;
  config.strategy = strategy;

  switch (strategy) {
  case AIStrategy::Aggressive:
    config.aggression_modifier = 1.5F;
    config.defense_modifier = 0.7F;
    config.expansion_priority = 0.9F;
    config.production_rate_modifier = 1.2F;
    config.min_attack_force = 1.05F;
    config.retreat_threshold = 0.15F;
    config.harassment_range = 0.0F;
    config.target_builder_count = 2;
    config.base_home_target = 4;
    config.desired_barracks_count = 3;
    config.desired_defense_tower_count = 1;
    config.desired_wall_segment_count = 0;
    config.desired_catapult_count = 1;
    config.desired_assembly_size = 4;
    config.reactive_attack_size = 2;
    config.proactive_attack_size = 4;
    config.reserve_units = 0;
    config.harass_units = 1;
    config.desired_outpost_barracks_count = 1;
    config.outpost_home_target = 1;
    config.assembly_radius = 10.0F;
    config.gather_spacing = 1.4F;
    config.attack_formation_spacing = 2.2F;
    config.scouting_distance = 48.0F;
    config.reserve_hold_radius = 6.5F;
    config.local_response_radius = 28.0F;
    config.max_local_responders = 4;
    config.expansion_site_distance = 32.0F;
    break;

  case AIStrategy::Defensive:
    config.aggression_modifier = 0.5F;
    config.defense_modifier = 1.8F;
    config.expansion_priority = 0.5F;
    config.production_rate_modifier = 1.3F;
    config.min_attack_force = 1.50F;
    config.retreat_threshold = 0.40F;
    config.harassment_range = 0.0F;
    config.target_builder_count = 4;
    config.base_home_target = 5;
    config.desired_barracks_count = 1;
    config.desired_defense_tower_count = 3;
    config.desired_wall_segment_count = 3;
    config.desired_catapult_count = 1;
    config.desired_assembly_size = 6;
    config.reactive_attack_size = 3;
    config.proactive_attack_size = 7;
    config.reserve_units = 2;
    config.harass_units = 0;
    config.desired_outpost_barracks_count = 0;
    config.outpost_home_target = 0;
    config.assembly_radius = 14.0F;
    config.gather_spacing = 1.8F;
    config.attack_formation_spacing = 3.0F;
    config.scouting_distance = 36.0F;
    config.reserve_hold_radius = 11.5F;
    config.local_response_radius = 24.0F;
    config.max_local_responders = 3;
    config.expansion_site_distance = 22.0F;
    break;

  case AIStrategy::Expansionist:
    config.aggression_modifier = 0.8F;
    config.defense_modifier = 1.0F;
    config.expansion_priority = 2.0F;
    config.production_rate_modifier = 1.1F;
    config.min_attack_force = 1.15F;
    config.retreat_threshold = 0.30F;
    config.harassment_range = 0.0F;
    config.target_builder_count = 4;
    config.base_home_target = 3;
    config.desired_barracks_count = 2;
    config.desired_defense_tower_count = 1;
    config.desired_wall_segment_count = 0;
    config.desired_catapult_count = 0;
    config.desired_assembly_size = 5;
    config.reactive_attack_size = 2;
    config.proactive_attack_size = 5;
    config.reserve_units = 1;
    config.harass_units = 1;
    config.desired_outpost_barracks_count = 2;
    config.outpost_home_target = 1;
    config.assembly_radius = 13.0F;
    config.gather_spacing = 1.6F;
    config.attack_formation_spacing = 2.5F;
    config.scouting_distance = 44.0F;
    config.reserve_hold_radius = 8.5F;
    config.local_response_radius = 24.0F;
    config.max_local_responders = 3;
    config.full_recall_on_base_threat = true;
    config.expansion_site_distance = 34.0F;
    break;

  case AIStrategy::Economic:
    config.aggression_modifier = 0.6F;
    config.defense_modifier = 1.2F;
    config.expansion_priority = 1.0F;
    config.production_rate_modifier = 1.5F;
    config.min_attack_force = 1.45F;
    config.retreat_threshold = 0.35F;
    config.harassment_range = 0.0F;
    config.target_builder_count = 5;
    config.base_home_target = 6;
    config.desired_barracks_count = 2;
    config.desired_defense_tower_count = 1;
    config.desired_wall_segment_count = 0;
    config.desired_catapult_count = 1;
    config.desired_assembly_size = 7;
    config.reactive_attack_size = 3;
    config.proactive_attack_size = 8;
    config.reserve_units = 2;
    config.harass_units = 1;
    config.desired_outpost_barracks_count = 1;
    config.outpost_home_target = 1;
    config.assembly_radius = 15.0F;
    config.gather_spacing = 1.8F;
    config.attack_formation_spacing = 2.8F;
    config.scouting_distance = 40.0F;
    config.reserve_hold_radius = 10.0F;
    config.expansion_site_distance = 28.0F;
    config.local_response_radius = 22.0F;
    config.max_local_responders = 2;
    break;

  case AIStrategy::Harasser:
    config.aggression_modifier = 1.3F;
    config.defense_modifier = 0.8F;
    config.expansion_priority = 0.85F;
    config.production_rate_modifier = 1.0F;
    config.min_attack_force = 1.00F;
    config.retreat_threshold = 0.45F;
    config.harassment_range = 60.0F;
    config.target_builder_count = 3;
    config.base_home_target = 4;
    config.desired_barracks_count = 2;
    config.desired_defense_tower_count = 1;
    config.desired_wall_segment_count = 0;
    config.desired_catapult_count = 0;
    config.desired_assembly_size = 3;
    config.reactive_attack_size = 1;
    config.proactive_attack_size = 3;
    config.reserve_units = 0;
    config.harass_units = 2;
    config.desired_outpost_barracks_count = 1;
    config.outpost_home_target = 0;
    config.assembly_radius = 9.0F;
    config.gather_spacing = 1.3F;
    config.attack_formation_spacing = 1.9F;
    config.scouting_distance = 60.0F;
    config.reserve_hold_radius = 5.5F;
    config.expansion_site_distance = 30.0F;
    config.local_response_radius = 20.0F;
    config.max_local_responders = 2;
    break;

  case AIStrategy::Rusher:
    config.aggression_modifier = 2.0F;
    config.defense_modifier = 0.5F;
    config.expansion_priority = 0.3F;
    config.production_rate_modifier = 0.9F;
    config.min_attack_force = 0.85F;
    config.retreat_threshold = 0.10F;
    config.harassment_range = 0.0F;
    config.target_builder_count = 4;
    config.base_home_target = 4;
    config.desired_barracks_count = 2;
    config.desired_defense_tower_count = 0;
    config.desired_wall_segment_count = 0;
    config.desired_catapult_count = 0;
    config.desired_assembly_size = 3;
    config.reactive_attack_size = 1;
    config.proactive_attack_size = 3;
    config.reserve_units = 0;
    config.harass_units = 1;
    config.desired_outpost_barracks_count = 0;
    config.outpost_home_target = 0;
    config.assembly_radius = 9.0F;
    config.gather_spacing = 1.2F;
    config.attack_formation_spacing = 1.8F;
    config.scouting_distance = 52.0F;
    config.reserve_hold_radius = 5.0F;
    config.expansion_site_distance = 24.0F;
    config.local_response_radius = 22.0F;
    config.max_local_responders = 3;
    break;

  case AIStrategy::SepulcherDefense:
    config.aggression_modifier = 0.35F;
    config.defense_modifier = 2.2F;
    config.expansion_priority = 0.0F;
    config.production_rate_modifier = 1.0F;
    config.min_attack_force = 2.00F;
    config.retreat_threshold = 0.20F;
    config.harassment_range = 0.0F;
    config.target_builder_count = 0;
    config.base_home_target = 0;
    config.desired_barracks_count = 0;
    config.desired_defense_tower_count = 0;
    config.desired_wall_segment_count = 0;
    config.desired_catapult_count = 0;
    config.desired_assembly_size = 8;
    config.reactive_attack_size = 1;
    config.proactive_attack_size = 14;
    config.reserve_units = 6;
    config.harass_units = 0;
    config.desired_outpost_barracks_count = 0;
    config.outpost_home_target = 0;
    config.assembly_radius = 11.0F;
    config.gather_spacing = 1.6F;
    config.attack_formation_spacing = 2.2F;
    config.scouting_distance = 22.0F;
    config.reserve_hold_radius = 10.0F;
    config.expansion_site_distance = 18.0F;
    config.local_response_radius = 28.0F;
    config.max_local_responders = 4;
    break;

  case AIStrategy::Balanced:
  default:
    config.aggression_modifier = 1.0F;
    config.defense_modifier = 1.0F;
    config.expansion_priority = 1.0F;
    config.production_rate_modifier = 1.0F;
    config.min_attack_force = 1.25F;
    config.retreat_threshold = 0.25F;
    config.harassment_range = 0.0F;
    config.target_builder_count = 3;
    config.base_home_target = 4;
    config.desired_barracks_count = 2;
    config.desired_defense_tower_count = 1;
    config.desired_wall_segment_count = 1;
    config.desired_catapult_count = 1;
    config.desired_assembly_size = 5;
    config.reactive_attack_size = 2;
    config.proactive_attack_size = 5;
    config.reserve_units = 1;
    config.harass_units = 0;
    config.desired_outpost_barracks_count = 1;
    config.outpost_home_target = 1;
    config.assembly_radius = 12.0F;
    config.gather_spacing = 1.5F;
    config.attack_formation_spacing = 2.5F;
    config.scouting_distance = 40.0F;
    config.reserve_hold_radius = 8.0F;
    config.expansion_site_distance = 28.0F;
    config.local_response_radius = 26.0F;
    config.max_local_responders = 3;
    break;
  }

  return config;
}

} // namespace

auto AIStrategyFactory::parse_strategy(const QString& strategy_str) -> AIStrategy {
  QString const lower = strategy_str.toLower();

  if (lower == "aggressive") {
    return AIStrategy::Aggressive;
  }
  if (lower == "defensive") {
    return AIStrategy::Defensive;
  }
  if (lower == "expansionist") {
    return AIStrategy::Expansionist;
  }
  if (lower == "economic") {
    return AIStrategy::Economic;
  }
  if (lower == "harasser" || lower == "harassment") {
    return AIStrategy::Harasser;
  }
  if (lower == "rusher" || lower == "rush") {
    return AIStrategy::Rusher;
  }
  if (lower == "sepulcher_defense" || lower == "undead_defense") {
    return AIStrategy::SepulcherDefense;
  }

  return AIStrategy::Balanced;
}

auto AIStrategyFactory::parse_posture(const QString& posture_str,
                                      AIPosture fallback) -> AIPosture {
  const QString lower = posture_str.trimmed().toLower();
  if (lower == "garrison" || lower == "hold" || lower == "defend") {
    return AIPosture::Garrison;
  }
  if (lower == "field" || lower == "open" || lower == "expand") {
    return AIPosture::Field;
  }
  return fallback;
}

auto AIStrategyFactory::strategy_to_string(AIStrategy strategy) -> QString {
  switch (strategy) {
  case AIStrategy::Balanced:
    return QStringLiteral("balanced");
  case AIStrategy::Aggressive:
    return QStringLiteral("aggressive");
  case AIStrategy::Defensive:
    return QStringLiteral("defensive");
  case AIStrategy::Expansionist:
    return QStringLiteral("expansionist");
  case AIStrategy::Economic:
    return QStringLiteral("economic");
  case AIStrategy::Harasser:
    return QStringLiteral("harasser");
  case AIStrategy::Rusher:
    return QStringLiteral("rusher");
  case AIStrategy::SepulcherDefense:
    return QStringLiteral("sepulcher_defense");
  }
  return QStringLiteral("balanced");
}

auto AIStrategyFactory::posture_to_string(AIPosture posture) -> QString {
  return posture == AIPosture::Garrison ? QStringLiteral("garrison")
                                        : QStringLiteral("field");
}

auto AIStrategyFactory::state_to_string(AIState state) -> QString {
  switch (state) {
  case AIState::Idle:
    return QStringLiteral("idle");
  case AIState::Gathering:
    return QStringLiteral("gathering");
  case AIState::Attacking:
    return QStringLiteral("attacking");
  case AIState::Defending:
    return QStringLiteral("defending");
  case AIState::Retreating:
    return QStringLiteral("retreating");
  case AIState::Expanding:
    return QStringLiteral("expanding");
  }
  return QStringLiteral("idle");
}

auto AIStrategyFactory::create_config(const AIPlayerProfile& profile)
    -> AIStrategyConfig {
  AIStrategyConfig config = base_config_for(profile.strategy);
  config.posture = profile.posture;
  config.runs_economy = profile.runs_economy;
  config.doctrine = profile.doctrine;
  if (profile.doctrine != nullptr && profile.doctrine->expansion.authored) {
    const auto& exp = profile.doctrine->expansion;
    if (!exp.enabled) {
      config.expansion_priority = std::min(config.expansion_priority, 0.4F);
      config.desired_outpost_barracks_count = 0;
    } else {
      config.expansion_priority = std::max(config.expansion_priority, 1.1F);
      if (exp.outpost_barracks >= 0) {
        config.desired_outpost_barracks_count = exp.outpost_barracks;
      }
    }
  }
  apply_personality(config,
                    profile.personality.aggression,
                    profile.personality.defense,
                    profile.personality.harassment);
  if (!profile.difficulty.isEmpty()) {
    apply_difficulty(config, profile.difficulty);
  }
  return config;
}

auto AIStrategyFactory::create_config(AIStrategy strategy) -> AIStrategyConfig {
  AIStrategyConfig config = base_config_for(strategy);
  clamp_style_targets(config);
  return config;
}

void AIStrategyFactory::apply_personality(AIStrategyConfig& config,
                                          float aggression,
                                          float defense,
                                          float harassment) {
  aggression = std::clamp(aggression, 0.0F, 1.0F);
  defense = std::clamp(defense, 0.0F, 1.0F);
  harassment = std::clamp(harassment, 0.0F, 1.0F);

  config.personality.aggression = aggression;
  config.personality.defense = defense;
  config.personality.harassment = harassment;

  // Centered personality axes in [-1, +1] drive smooth, continuous tuning
  // instead of abrupt cliffs at 0.35 / 0.65.
  float const agg_axis = (aggression - 0.5F) * 2.0F;
  float const def_axis = (defense - 0.5F) * 2.0F;
  float const har_axis = (harassment - 0.5F) * 2.0F;

  config.aggression_modifier *= (1.0F + agg_axis * 0.30F);
  config.defense_modifier *= (1.0F + def_axis * 0.30F);
  config.retreat_threshold *= (1.0F + def_axis * 0.25F - agg_axis * 0.10F);
  config.min_attack_force *= (1.0F - agg_axis * 0.18F + def_axis * 0.18F);

  config.attack_formation_spacing +=
      def_axis * 0.35F - agg_axis * 0.25F - har_axis * 0.15F;
  config.reserve_hold_radius += def_axis * 1.8F - agg_axis * 0.9F;
  config.assembly_radius += def_axis * 1.5F - agg_axis * 0.5F;
  config.local_response_radius += agg_axis * 4.0F + def_axis * 2.0F;
  config.scouting_distance += har_axis * 12.0F + agg_axis * 4.0F;
  config.expansion_site_distance += agg_axis * 3.0F + har_axis * 3.0F - def_axis * 2.0F;

  const int agg_shift = static_cast<int>(std::lround(agg_axis));
  const int def_shift = static_cast<int>(std::lround(def_axis));
  config.desired_assembly_size += def_shift - agg_shift;
  config.reactive_attack_size += def_shift - std::max(0, agg_shift);
  config.proactive_attack_size += def_shift - agg_shift;
  config.reserve_units += std::max(0, def_shift) - std::max(0, agg_shift);
  config.desired_defense_tower_count += std::max(0, def_shift);
  config.desired_wall_segment_count += std::max(0, def_shift);
  config.target_builder_count += std::max(0, def_shift);
  config.desired_barracks_count += std::max(0, agg_shift);
  config.max_local_responders += std::max(0, agg_shift) - std::max(0, def_shift);

  // Enable skirmishing/raiding smoothly for commanders with >= 0.45 harassment
  // (e.g. Marcellus 0.45, Hannibal 0.65, Hasdrubal 0.95) while keeping low-
  // harassment commanders (< 0.35) focused on their main force.
  if (harassment < 0.35F) {
    config.harass_units = 0;
    config.harassment_range = 0.0F;
  } else if (harassment >= 0.45F) {
    const float raid_drive = (harassment - 0.35F) / 0.65F;
    config.harassment_range =
        std::max(config.harassment_range, 28.0F + raid_drive * 52.0F);
    if (harassment > 0.65F) {
      config.harass_units = std::max(config.harass_units + 1, 2);
      config.gather_spacing -= 0.1F;
    } else if (config.harass_units == 0 && config.strategy != AIStrategy::Defensive &&
               config.strategy != AIStrategy::SepulcherDefense) {
      config.harass_units = 1;
    }
  }

  clamp_style_targets(config);
}

void AIStrategyFactory::apply_difficulty(AIStrategyConfig& config,
                                         const QString& difficulty) {
  const QString normalized = difficulty.trimmed().toLower();
  config.difficulty.level =
      normalized.isEmpty() ? QStringLiteral("normal") : normalized;

  config.difficulty.update_interval_multiplier = 1.0F;
  config.difficulty.production_rate_multiplier = 1.0F;
  config.difficulty.scouting_distance_multiplier = 1.0F;

  if (normalized == "easy") {
    config.difficulty.update_interval_multiplier = 1.35F;
    config.difficulty.production_rate_multiplier = 0.80F;
    config.difficulty.scouting_distance_multiplier = 0.90F;
  } else if (normalized == "hard") {
    config.difficulty.update_interval_multiplier = 0.90F;
    config.difficulty.production_rate_multiplier = 1.10F;
    config.difficulty.scouting_distance_multiplier = 1.10F;
  } else if (normalized == "very_hard") {
    config.difficulty.update_interval_multiplier = 0.75F;
    config.difficulty.production_rate_multiplier = 1.20F;
    config.difficulty.scouting_distance_multiplier = 1.20F;
  }

  config.scouting_distance = std::clamp(
      config.scouting_distance * config.difficulty.scouting_distance_multiplier,
      20.0F,
      120.0F);
}

} // namespace Game::Systems::AI
