#include <QJsonArray>

#include <cstddef>
#include <type_traits>
#include <utility>
#include <vector>

#include "../core/component.h"
#include "../core/entity.h"
#include "../util/checkpoint_values.h"
#include "checkpoint_fields.h"
#include "entity_codec.h"

namespace Engine::Core::EntityCodec {
namespace {

using Game::CheckpointValues::read;
using Game::CheckpointValues::read_tuple;
using Game::CheckpointValues::write;
using Game::CheckpointValues::write_tuple;

using Checkpoint::action_fields;
using Checkpoint::fields;
using Checkpoint::hilltop_fields;
using Checkpoint::queue_fields;
using Checkpoint::swing_fields;

template <typename T>
void write_component(const Entity& entity, QJsonObject& out, const char* key) {
  if (const auto* component = entity.registry()->try_get<const T>(entity.get_id())) {
    out[QLatin1String(key)] = write_tuple(fields(*component));
  }
}

template <typename T>
auto read_component(Entity& entity, const QJsonObject& in, const char* key) -> bool {
  const auto value = in.value(QLatin1String(key));
  if (value.isUndefined()) {
    return true;
  }
  auto* component = get_or_add_component<T>(&entity);
  return component != nullptr && read_tuple(value, fields(*component));
}

// These components all use a single positional tuple. Visit in the original
// order so restoration still stops at the first malformed component.
template <typename Visit>
auto visit_tuples(Visit visit) -> bool {
  return visit(std::type_identity<CommanderComponent>{}, "direct_control") &&
         visit(std::type_identity<CommanderBodyControlComponent>{}, "commander_body") &&
         visit(std::type_identity<CommanderGuardComponent>{}, "commander_guard") &&
         visit(std::type_identity<RpgHealthComponent>{}, "commander_health") &&
         visit(std::type_identity<RpgCommanderAimComponent>{}, "commander_aim") &&
         visit(std::type_identity<RpgCommanderTargetComponent>{},
               "commander_targets") &&
         visit(std::type_identity<EngagementSlotComponent>{}, "engagement_slot") &&
         visit(std::type_identity<TargetCommitmentComponent>{}, "target_commitment") &&
         visit(std::type_identity<CohortMembershipComponent>{}, "cohort") &&
         visit(std::type_identity<DeathAnimationComponent>{}, "death") &&
         visit(std::type_identity<BloodStainComponent>{}, "blood_stain") &&
         visit(std::type_identity<CombatLaunchComponent>{}, "combat_launch") &&
         visit(std::type_identity<AttackComponent>{}, "attack_extras") &&
         visit(std::type_identity<CombatStateComponent>{}, "combat_state_extras") &&
         visit(std::type_identity<StaminaComponent>{}, "stamina_regen") &&
         visit(std::type_identity<WildlifeComponent>{}, "wildlife_timers") &&
         visit(std::type_identity<ForestCoverComponent>{}, "forest_cover") &&
         visit(std::type_identity<BuilderProductionComponent>{}, "builder_work") &&
         visit(std::type_identity<CaptureComponent>{}, "capture_lock") &&
         visit(std::type_identity<WallSegmentComponent>{}, "wall_links") &&
         visit(std::type_identity<AssaultWaveComponent>{}, "assault_wave") &&
         visit(std::type_identity<ThreatAlertComponent>{}, "threat_alert") &&
         visit(std::type_identity<MotionPresentationComponent>{}, "motion") &&
         visit(std::type_identity<UnitComponent>{}, "unit_layout_override") &&
         visit(std::type_identity<UnitLayoutStateComponent>{},
               "unit_layout_transition");
}

void write_active_action(const Entity& entity, QJsonObject& out) {
  if (const auto* action =
          entity.registry()->try_get<const RpgCommanderActionComponent>(
              entity.get_id())) {
    QJsonArray hits;
    for (std::size_t index = 0; index < action->hit_target_ids.size(); ++index) {
      hits.append(write(action->hit_target_ids[index],
                        action->hit_target_soldier_slots[index]));
    }
    out["commander_action"] =
        QJsonObject{{"state", write_tuple(action_fields(*action))}, {"hits", hits}};
  }
}

auto read_active_action(Entity& entity, const QJsonObject& in) -> bool {
  if (!in.contains("commander_action")) {
    return true;
  }
  const auto value = in.value("commander_action").toObject();
  const auto hits = value.value("hits").toArray();
  auto* action = get_or_add_component<RpgCommanderActionComponent>(&entity);
  if (action == nullptr || !read_tuple(value.value("state"), action_fields(*action)) ||
      hits.size() != static_cast<qsizetype>(action->hit_target_ids.size()) ||
      action->hit_target_count > action->hit_target_ids.size()) {
    return false;
  }
  for (std::size_t index = 0; index < action->hit_target_ids.size(); ++index) {
    if (!read(hits.at(static_cast<qsizetype>(index)),
              action->hit_target_ids[index],
              action->hit_target_soldier_slots[index])) {
      return false;
    }
  }
  return true;
}

void write_intents(const Entity& entity, QJsonObject& out) {
  if (const auto* queue = entity.registry()->try_get<const CombatIntentQueueComponent>(
          entity.get_id())) {
    QJsonArray entries;
    for (std::size_t index = 0; index < queue->count; ++index) {
      const auto& intent = queue->entries[index];
      entries.append(QJsonObject{
          {"intent", write(intent.type, intent.has_swing, intent.pressed_at)},
          {"swing", write_tuple(swing_fields(intent.swing))}});
    }
    out["combat_intents"] =
        QJsonObject{{"state", write_tuple(queue_fields(*queue))}, {"entries", entries}};
  }
}

auto read_intents(Entity& entity, const QJsonObject& in) -> bool {
  if (!in.contains("combat_intents")) {
    return true;
  }
  const auto value = in.value("combat_intents").toObject();
  const auto entries = value.value("entries").toArray();
  CombatIntentQueueComponent queue;
  if (!value.value("entries").isArray() ||
      entries.size() > static_cast<qsizetype>(queue.entries.size()) ||
      !read_tuple(value.value("state"), queue_fields(queue))) {
    return false;
  }
  for (const auto record : entries) {
    const auto row = record.toObject();
    auto& intent = queue.entries[queue.count++];
    auto stored = row.value("intent").toArray();
    if (stored.size() == 4) {
      stored.removeLast(); // The input port owns how long attack has been held.
    }
    if (!read(stored, intent.type, intent.has_swing, intent.pressed_at) ||
        !read_tuple(row.value("swing"), swing_fields(intent.swing))) {
      return false;
    }
  }
  entity.registry()->emplace<CombatIntentQueueComponent>(entity.get_id(),
                                                         std::move(queue));
  return true;
}

template <typename Entry>
auto write_list(const std::vector<Entry>& entries) -> QJsonArray {
  QJsonArray rows;
  for (const auto& entry : entries) {
    rows.append(write_tuple(fields(entry)));
  }
  return rows;
}

template <typename Entry>
auto read_list(const QJsonValue& value, std::vector<Entry>& entries) -> bool {
  if (!value.isArray()) {
    return false;
  }
  const auto rows = value.toArray();
  for (const auto row : rows) {
    if (!read_tuple(row, fields(entries.emplace_back()))) {
      return false;
    }
  }
  return true;
}

auto write_contact(const FormationContactComponent& contact) -> QJsonObject {
  QJsonArray fronts;
  for (const auto& front : contact.fronts) {
    fronts.append(QJsonObject{{"state", write_tuple(fields(front))},
                              {"pairs", write_list(front.engagement_pairs)}});
  }
  QJsonArray indices;
  for (const auto index : contact.engaged_soldier_indices) {
    indices.append(index);
  }
  return {{"state", write_tuple(fields(contact))},
          {"indices", indices},
          {"pairs", write_list(contact.engagement_pairs)},
          {"fronts", fronts}};
}

auto read_contact(const QJsonObject& data, FormationContactComponent& contact) -> bool {
  if (!read_tuple(data.value("state"), fields(contact)) ||
      !read_list(data.value("pairs"), contact.engagement_pairs) ||
      !data.value("indices").isArray() || !data.value("fronts").isArray()) {
    return false;
  }
  for (const auto row : data.value("indices").toArray()) {
    std::uint16_t index = 0;
    if (!Game::CheckpointValues::decode(row, index)) {
      return false;
    }
    contact.engaged_soldier_indices.push_back(index);
  }
  for (const auto row : data.value("fronts").toArray()) {
    const auto front_data = row.toObject();
    auto& front = contact.fronts.emplace_back();
    if (!read_tuple(front_data.value("state"), fields(front)) ||
        !read_list(front_data.value("pairs"), front.engagement_pairs)) {
      return false;
    }
  }
  return true;
}

void write_construction_ghost(const Entity& entity, QJsonObject& out) {
  if (const auto* ghost =
          entity.registry()->try_get<const ConstructionPreviewComponent>(
              entity.get_id())) {
    out["construction_ghost"] =
        QJsonObject{{"state", write_tuple(fields(*ghost))},
                    {"product", QString::fromStdString(ghost->product_type)}};
  }
}

auto read_construction_ghost(Entity& entity, const QJsonObject& in) -> bool {
  if (!in.contains("construction_ghost")) {
    return true;
  }
  const auto data = in.value("construction_ghost").toObject();
  ConstructionPreviewComponent ghost;
  if (!read_tuple(data.value("state"), fields(ghost)) ||
      !data.value("product").isString()) {
    return false;
  }
  ghost.product_type = data.value("product").toString().toStdString();
  entity.registry()->emplace<ConstructionPreviewComponent>(entity.get_id(),
                                                           std::move(ghost));
  return true;
}

void write_traversal(const Entity& entity, QJsonObject& out) {
  if (const auto* traversal =
          entity.registry()->try_get<const UnitTraversalLayoutStateComponent>(
              entity.get_id())) {
    QJsonArray mapping;
    for (const auto index : traversal->stable_slot_mapping) {
      mapping.append(index);
    }
    out["traversal"] = QJsonObject{{"state", write_tuple(fields(*traversal))},
                                   {"hilltop", write_tuple(hilltop_fields(*traversal))},
                                   {"mapping", mapping},
                                   {"soldiers", write_list(traversal->slot_states)}};
  }
}

auto read_traversal(Entity& entity, const QJsonObject& in) -> bool {
  if (!in.contains("traversal")) {
    return true;
  }
  const auto data = in.value("traversal").toObject();
  UnitTraversalLayoutStateComponent traversal;
  if (!read_tuple(data.value("state"), fields(traversal)) ||
      !read_tuple(data.value("hilltop"), hilltop_fields(traversal)) ||
      !data.value("mapping").isArray() ||
      !read_list(data.value("soldiers"), traversal.slot_states)) {
    return false;
  }
  for (const auto row : data.value("mapping").toArray()) {
    std::uint16_t index = 0;
    if (!Game::CheckpointValues::decode(row, index)) {
      return false;
    }
    traversal.stable_slot_mapping.push_back(index);
  }
  entity.registry()->emplace<UnitTraversalLayoutStateComponent>(entity.get_id(),
                                                                std::move(traversal));
  return true;
}

// Variable-length records are validated in isolation. Only publish a
// component once all its rows and the header have been decoded successfully.
template <typename T, typename Decode>
auto restore_record(Entity& entity,
                    const QJsonObject& in,
                    const char* key,
                    Decode decode) -> bool {
  const auto value = in.value(QLatin1String(key));
  if (value.isUndefined()) {
    return true;
  }
  T record;
  if (!decode(value, record)) {
    return false;
  }
  entity.registry()->emplace<T>(entity.get_id(), std::move(record));
  return true;
}

template <typename T, typename Rows>
void write_rows(const Entity& entity,
                QJsonObject& out,
                const char* key,
                const char* rows_key,
                Rows T::*member) {
  const auto* record = entity.registry()->try_get<const T>(entity.get_id());
  if (record == nullptr) {
    return;
  }
  out[QLatin1String(key)] =
      QJsonObject{{"state", write_tuple(fields(*record))},
                  {QLatin1String(rows_key), write_list(record->*member)}};
}

template <typename T, typename Rows>
auto read_rows(Entity& entity,
               const QJsonObject& in,
               const char* key,
               const char* rows_key,
               Rows T::*member) -> bool {
  return restore_record<T>(entity, in, key, [&](const QJsonValue& value, T& record) {
    const auto data = value.toObject();
    return read_tuple(data.value("state"), fields(record)) &&
           read_list(data.value(QLatin1String(rows_key)), record.*member);
  });
}

void write_formation(const Entity& entity, QJsonObject& out) {
  write_rows(entity,
             out,
             "formation_motion",
             "soldiers",
             &FormationPresentationComponent::soldiers);
  if (const auto* contact = entity.registry()->try_get<const FormationContactComponent>(
          entity.get_id())) {
    out["formation_contact"] = write_contact(*contact);
  }
  if (const auto* roster =
          entity.registry()->try_get<const FormationRosterPresentationComponent>(
              entity.get_id())) {
    QJsonArray alive;
    for (const auto member : roster->alive) {
      alive.append(member);
    }
    out["formation_roster"] =
        QJsonObject{{"state", write_tuple(fields(*roster))}, {"alive", alive}};
  }
  if (auto const* hits = entity.get_component<FormationHitPresentationComponent>()) {
    QJsonArray rows;
    for (auto const& hit : hits->slot_hits) {
      if (hit.remaining > 0.0F) {
        rows.append(write_tuple(fields(hit)));
      }
    }
    out["formation_hit"] =
        QJsonObject{{"revision", static_cast<qint64>(hits->revision)}, {"hits", rows}};
  }
  if (const auto* casualties =
          entity.registry()->try_get<const SoldierCasualtyAnimationComponent>(
              entity.get_id())) {
    out["soldier_casualties"] = write_list(casualties->entries);
  }
  write_rows(entity, out, "squad_reform", "soldiers", &SquadReformComponent::soldiers);
}

auto read_roster(const QJsonValue& value,
                 FormationRosterPresentationComponent& roster) -> bool {
  const auto data = value.toObject();
  const auto members = data.value("alive");
  if (!read_tuple(data.value("state"), fields(roster)) || !members.isArray()) {
    return false;
  }
  for (const auto row : members.toArray()) {
    std::uint8_t alive = 0;
    if (!Game::CheckpointValues::decode(row, alive) || alive > 1) {
      return false;
    }
    roster.alive.push_back(alive);
  }
  return true;
}

auto read_formation_hits(const QJsonValue& value,
                         FormationHitPresentationComponent& hits) -> bool {
  const auto data = value.toObject();
  auto const rows = data.value("hits").toArray();
  if (!data.value("hits").isArray() ||
      !Game::CheckpointValues::decode(data.value("revision"), hits.revision) ||
      rows.size() > static_cast<qsizetype>(hits.slot_hits.size())) {
    return false;
  }
  std::size_t index = 0;
  for (auto const row : rows) {
    if (!read_tuple(row, fields(hits.slot_hits[index++]))) {
      return false;
    }
  }
  return true;
}

auto read_formation(Entity& entity, const QJsonObject& in) -> bool {
  const auto contact = [](const QJsonValue& value, FormationContactComponent& record) {
    return read_contact(value.toObject(), record);
  };
  const auto casualties = [](const QJsonValue& value,
                             SoldierCasualtyAnimationComponent& record) {
    return read_list(value, record.entries);
  };
  return read_rows(entity,
                   in,
                   "formation_motion",
                   "soldiers",
                   &FormationPresentationComponent::soldiers) &&
         restore_record<FormationContactComponent>(
             entity, in, "formation_contact", contact) &&
         restore_record<FormationRosterPresentationComponent>(
             entity, in, "formation_roster", read_roster) &&
         restore_record<FormationHitPresentationComponent>(
             entity, in, "formation_hit", read_formation_hits) &&
         restore_record<SoldierCasualtyAnimationComponent>(
             entity, in, "soldier_casualties", casualties) &&
         read_rows(
             entity, in, "squad_reform", "soldiers", &SquadReformComponent::soldiers);
}

} // namespace

void write_checkpoint_components(const Entity& entity, QJsonObject& out) {
  QJsonObject components;
  visit_tuples([&]<typename T>(std::type_identity<T>, const char* key) {
    write_component<T>(entity, components, key);
    return true;
  });
  write_construction_ghost(entity, components);
  write_traversal(entity, components);
  write_formation(entity, components);
  write_rows(entity,
             components,
             "rpg_engagement",
             "slots",
             &RpgEngagementComponent::engagement_slots);
  write_active_action(entity, components);
  write_intents(entity, components);
  if (!components.isEmpty()) {
    out["checkpoint_components"] = components;
  }
}

auto read_checkpoint_components(Entity& entity, const QJsonObject& snapshot) -> bool {
  const auto components = snapshot.value("checkpoint_components").toObject();
  const auto restore = [&]<typename T>(std::type_identity<T>, const char* key) {
    return read_component<T>(entity, components, key);
  };
  return visit_tuples(restore) && read_construction_ghost(entity, components) &&
         read_traversal(entity, components) && read_formation(entity, components) &&
         read_rows(entity,
                   components,
                   "rpg_engagement",
                   "slots",
                   &RpgEngagementComponent::engagement_slots) &&
         read_active_action(entity, components) && read_intents(entity, components);
}

} // namespace Engine::Core::EntityCodec
