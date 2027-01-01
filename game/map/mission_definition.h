#pragma once

#include <QString>
#include <QStringList>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

#include "../systems/nation_id.h"
#include "../systems/resource_types.h"

namespace Game::Mission {

struct Position {
  float x = 0.0F;
  float z = 0.0F;
};

enum class UnitBehavior {
  Strategic,
  Guard,
  Hold,
  Patrol,
  FollowCommander
};

struct UnitSetup {
  QString type;
  int count = 1;

  QString nation;
  Position position;
  UnitBehavior behavior = UnitBehavior::Strategic;
  float guard_radius = 10.0F;
  std::optional<float> facing;
  std::vector<Position> patrol_waypoints;

  bool difficulty_scaling = true;
  QString mod_troop_id{};
};

struct BuildingSetup {
  QString type;
  Position position;
  int max_population = 60;
};

using Resources = Game::Systems::ResourceAmounts;

struct AIPersonality {
  float aggression = 0.5F;
  float defense = 0.5F;
  float harassment = 0.5F;
};

struct WaveComposition {
  QString type;
  int count = 1;

  QString nation;
  bool elite = false;
  // Each of them is one fighter and no company. What a company of his kind has and does
  // is too much for one man, so his life and the strength of his blow can be given.
  bool lone = false;
  int health = 0;
  int damage = 0;
  QString title;
  QString mod_troop_id{};
};

enum class WaveTriggerMode {
  Time,
  AfterPreviousCleared,
  // A bout in the arena after the preceding one: a champion and whoever fights beside
  // him, each through his own gate, or a band without a champion.
  Duel
};

inline constexpr float k_default_wave_grace_seconds = 25.0F;
inline constexpr float k_default_wave_warning_seconds = 15.0F;

// What a mission author writes is what marches at Normal; only the difficulty the
// player chose scales it.
struct Wave {
  float timing = 0.0F;
  std::vector<WaveComposition> composition;
  Position entry_point;
  std::vector<Position> entry_points;
  WaveTriggerMode trigger = WaveTriggerMode::Time;
  float grace_seconds = k_default_wave_grace_seconds;
  float warning_seconds = k_default_wave_warning_seconds;
  std::optional<int> phase;
  QString archetype;
  QString label;
  QString convoy_checkpoint;
  // Where an ambush waits for the wagons. A commander who finds the camp first
  // springs it there and then, and a wave that waits for its horn never comes.
  std::optional<Position> camp;
  bool waits_for_horn = false;
  Resources clear_reward;
  // A reinforcement of the player's own side may wait for a deed instead of a
  // clock: taking the structure that stands at capture_site, or emptying the
  // named undead zone.
  std::optional<Position> capture_site;
  QString cleared_zone;

  [[nodiscard]] auto resolved_entry_points() const -> std::vector<Position> {
    if (!entry_points.empty()) {
      return entry_points;
    }
    return {entry_point};
  }
};

struct PlayerSetup {
  QString nation;
  QString faction;
  QString color;

  std::optional<int> team_id;
  std::vector<UnitSetup> starting_units;
  std::vector<BuildingSetup> starting_buildings;
  Game::Systems::ResourceOverlay starting_resources;
  // Troops who join the commander in the course of the mission.
  std::vector<Wave> reinforcements;

  QStringList historical_commanders;
  QString mod_nation_name{};
};

struct ConvoyWaypoint {
  Position position;
  QString id;
  QString name;
  // An optional roadside signal lets the commander send the wagons past a
  // live ambush. The raiders are still free to chase the column.
  std::optional<Position> signal;
};

struct ConvoyWagon {
  QString name;
  QString cargo;
  float repair_fraction = 0.0F;
  QString loss_report;
};

struct ConvoyDefinition {
  std::vector<ConvoyWagon> wagons;
  std::vector<ConvoyWaypoint> route;
  std::vector<Wave> reinforcements;
  float speed = 1.15F;
  float wagon_spacing = 5.0F;
  int wagon_health = 1400;
  float signal_seconds = 6.0F;
  QString delivery_report;
};

// The original gate releases the town's civilians when it falls. Everyone
// already out in the streets joins those sheltering at the listed places.
struct EvacuationDefinition {
  Position gate;
  Position destination;
  float radius = 0.0F;
  int bonus = 0;
  std::vector<Position> civilians;
};

// A dead officer who hunts the commander through the night. While he walks he
// calls the names of the fallen, and each one called rises unless the commander
// reaches the body in time. He withdraws when he is worn down to each share in
// `leaves_at`, and comes back. Like an errand he never bears on victory or defeat.
struct HauntingDefinition {
  QString caller;
  QString risen;
  QString nation;
  int owner_id = 0;
  int health = 0;
  int blow = 0;
  float first_visit = 0.0F;
  float returns_after = 0.0F;
  std::vector<float> leaves_at;
  float call_every = 0.0F;
  float reach_seconds = 0.0F;
  int gold = 0;
  QString name;
  QString brief;
  QString arrives;
  QString leaves;
  QString ends;
  QString call_name;
  QString called;
  QString laid_to_rest;
  QString answers;
};

// A small job on the side for a commander on foot. It pays, and it never bears on
// victory or defeat. A weapon lies at the one place on its route. Any other route
// is a run from the first place to the last within `seconds`, or the round a thief
// makes until he is caught.
struct ErrandDefinition {
  QString id;
  QString name;
  QString brief;
  QString started;
  QString late;
  QString done;
  std::vector<Position> route;
  // How far above the street its places lie: the roof a weapon is hidden on.
  float height = 0.0F;
  float seconds = 0.0F;
  bool thief = false;
  int gold = 0;
  QString weapon;
};

struct AISetup {
  QString id;
  QString nation;
  QString faction;
  QString color;
  QString difficulty;

  bool difficulty_scaling = true;
  std::optional<int> team_id;
  std::optional<QString> strategy;
  std::optional<QString> posture;

  // Left out: he raises no men, and what the mission places is all he has.
  bool economy = false;
  AIPersonality personality;
  std::vector<UnitSetup> starting_units;
  std::vector<BuildingSetup> starting_buildings;
  std::vector<Wave> waves;
  QStringList historical_commanders;
  QString mod_nation_name{};
};

struct Condition {
  QString type;
  QString description;
  std::optional<float> duration;
  std::optional<QString> structure_type;
  std::optional<QString> zone_id;
  std::vector<QString> structure_types;
  std::optional<int> min_count;
  std::optional<int> wave_count;
  std::optional<Resources> resources;
  bool protect_original = false;
};

struct MissionStage {
  QString id;
  QString title;
  QString description;
  QString hint;
  QString type;
  std::vector<QString> structure_types;
  // Left out: one structure, or every commander.
  std::optional<int> required_count;
  std::optional<float> duration;
  std::optional<int> wave_count;
  // Where the dead rise, for a stage that breaks their waves.
  std::optional<QString> zone_id;
  std::optional<Resources> resources;
  std::optional<Position> target;
  std::optional<float> target_radius;
};

enum class CommanderMessageTrigger {
  MissionStart,
  MissionVictory,
  MissionDefeat,
  StructureCaptured,
  CommanderDefeated,
  AttackLaunched,
  UnderAttack,
  FirstContact,
  HeavyLosses,
  NearDefeat,
  OwnerEliminated,
  WaveIncoming,
  WaveCleared,
  RequestGranted,
  RequestRefused,
  CallAccepted,
  CallRefused,
  AllyNeedsResources,
  GiftReceived,
  UndeadAwakened,
  UndeadStirring,
  UndeadCleared,
  TacticalSetback
};

[[nodiscard]] inline constexpr auto
commander_message_trigger_is_dialogue(CommanderMessageTrigger trigger) -> bool {
  switch (trigger) {
  case CommanderMessageTrigger::RequestGranted:
  case CommanderMessageTrigger::RequestRefused:
  case CommanderMessageTrigger::CallAccepted:
  case CommanderMessageTrigger::CallRefused:
  case CommanderMessageTrigger::AllyNeedsResources:
  case CommanderMessageTrigger::GiftReceived:
    return true;
  default:
    return false;
  }
}

[[nodiscard]] inline constexpr auto
commander_message_trigger_is_outcome(CommanderMessageTrigger trigger) -> bool {
  return trigger == CommanderMessageTrigger::MissionVictory ||
         trigger == CommanderMessageTrigger::MissionDefeat;
}

[[nodiscard]] inline constexpr auto
commander_message_trigger_is_chatter(CommanderMessageTrigger trigger) -> bool {
  switch (trigger) {
  case CommanderMessageTrigger::MissionStart:
  case CommanderMessageTrigger::MissionVictory:
  case CommanderMessageTrigger::MissionDefeat:
  case CommanderMessageTrigger::CommanderDefeated:
  case CommanderMessageTrigger::OwnerEliminated:
    return false;
  default:
    return !commander_message_trigger_is_dialogue(trigger);
  }
}

enum class CommanderMessageRole : std::uint8_t {
  Unset,
  Self,
  Player,
  AllyOfSpeaker,
  EnemyOfSpeaker,
  AllyOfPlayer,
  Any
};

enum class CommanderRelationship : std::uint8_t {
  Enemy,
  Ally
};

struct CommanderMessageCondition {

  std::optional<int> owner_id;
  bool owner_is_local = false;

  std::optional<int> by_owner_id;
  bool by_owner_is_local = false;

  CommanderMessageRole subject_role = CommanderMessageRole::Unset;
  CommanderMessageRole actor_role = CommanderMessageRole::Unset;

  std::optional<QString> subject_type;

  std::optional<QString> nation;

  std::optional<bool> final_wave;
  std::optional<int> wave_phase;

  std::optional<QString> reason;

  std::optional<Position> at;
  std::optional<float> radius;

  float cooldown = 0.0F;
};

inline constexpr float k_default_commander_message_seconds = 9.0F;

inline constexpr float k_commander_message_type_seconds_per_char = 0.022F;

inline constexpr float k_commander_message_read_seconds_per_char = 0.055F;

inline constexpr float k_commander_message_max_seconds = 20.0F;

inline constexpr float k_commander_chatter_min_gap_seconds = 12.0F;

inline constexpr float k_commander_chatter_expiry_seconds = 15.0F;

inline constexpr int k_commander_chatter_exempt_priority = 80;

inline constexpr int k_default_commander_chatter_per_match = 10;

inline constexpr float k_commander_dialogue_expiry_seconds = 20.0F;

inline constexpr int k_commander_intro_enemy_limit = 2;

inline constexpr int k_commander_intro_ally_limit = 1;

inline constexpr float k_commander_chatter_window_seconds = 90.0F;

inline constexpr int k_commander_chatter_per_window = 4;

inline constexpr int k_commander_bystander_chatter_per_window = 2;

inline constexpr int k_commander_chatter_speakers_at_full_budget = 3;

inline constexpr int k_commander_chatter_min_budget = 4;

[[nodiscard]] inline auto
legible_commander_message_seconds(int character_count,
                                  float authored_seconds) -> float {
  const float needed = static_cast<float>(std::max(0, character_count)) *
                       (k_commander_message_type_seconds_per_char +
                        k_commander_message_read_seconds_per_char);
  return std::max(authored_seconds, std::min(needed, k_commander_message_max_seconds));
}

struct CommanderMessage {
  QString id;

  QString speaker;

  QString pose;
  QString text;
  QString voice_cue;

  CommanderMessageTrigger trigger = CommanderMessageTrigger::MissionStart;
  CommanderMessageCondition condition;

  float delay = 0.0F;
  float duration = k_default_commander_message_seconds;
  int priority = 0;
  bool once = true;
};

struct CommanderVoicesPolicy {
  bool generic = true;
  std::vector<CommanderMessageTrigger> muted_triggers;
  std::vector<QString> muted_lines;
};

struct EventTrigger {
  QString type;
  std::optional<float> time;
};

struct EventAction {
  QString type;
  std::optional<QString> text;

  std::optional<QString> trap;
};

struct GameEvent {
  EventTrigger trigger;
  std::vector<EventAction> actions;
};

struct MissionDefinition {
  QString id;
  QString title;
  QString summary;
  QString map_path;
  std::optional<QString> teaching_goal;
  std::optional<QString> narrative_intent;
  std::optional<QString> historical_context;
  std::optional<QString> terrain_type;
  PlayerSetup player_setup;
  std::optional<ConvoyDefinition> convoy;
  std::optional<EvacuationDefinition> evacuation;
  std::vector<ErrandDefinition> errands;
  std::optional<HauntingDefinition> haunting;
  bool start_in_commander_mode = false;
  std::vector<AISetup> ai_setups;
  QString victory_mode = QStringLiteral("any");
  std::vector<Condition> victory_conditions;
  std::vector<Condition> defeat_conditions;
  std::vector<Condition> optional_objectives;
  std::vector<MissionStage> stages;
  std::vector<GameEvent> events;
  std::vector<CommanderMessage> commander_messages;
  CommanderVoicesPolicy commander_voices;
  bool include_ambient_undead = false;
  bool tutorial = false;
  // Whether a campaign brings the weapons it has won into this mission. A
  // mission that issues its own kit sets "campaign_armoury": false.
  bool carries_armoury = true;
};

} // namespace Game::Mission
