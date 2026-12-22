#include "ally_aid_behavior.h"

#include <QDebug>
#include <QtGlobal>

#include <algorithm>
#include <optional>
#include <unordered_set>
#include <utility>
#include <vector>

#include "../ai_doctrine_rules.h"
#include "../ai_formation.h"
#include "../ai_utils.h"
#include "systems/ai_system/ai_types.h"

namespace Game::Systems::AI {

namespace {

constexpr float k_aid_interval_seconds = 3.0F;
constexpr float k_aid_share = 0.5F;
constexpr int k_aid_minimum = 2;

auto pledged_defence(const AISnapshot& snapshot) -> std::optional<AllyCall> {
  for (const auto& pledge : snapshot.pledges) {
    if (pledge.kind == Game::Systems::AllyCallKind::Defend &&
        pledge.expires_at >= snapshot.game_time) {
      return AllyCall{pledge.requester, pledge.pos_x, pledge.pos_z, 0};
    }
  }
  return std::nullopt;
}

auto nearest_call(const AISnapshot& snapshot,
                  const AIContext& context) -> const AllyCall* {
  const AllyCall* best = nullptr;
  float best_sq = k_ally_aid_reach * k_ally_aid_reach;
  for (const auto& call : snapshot.allies_under_attack) {
    const float sq = distance_squared(
        call.pos_x, 0.0F, call.pos_z, context.base_pos_x, 0.0F, context.base_pos_z);
    if (sq <= best_sq) {
      best_sq = sq;
      best = &call;
    }
  }
  return best;
}

} // namespace

auto AllyAidBehavior::should_execute(const AISnapshot& snapshot,
                                     const AIContext& context) const -> bool {
  const bool pledged = pledged_defence(snapshot).has_value();
  if (holds_garrison(context.strategy_config) && !pledged) {
    return false;
  }
  const bool called = !snapshot.allies_under_attack.empty() || pledged;
  return called && context.has_base_anchor && !context.barracks_under_threat &&
         context.state != AIState::Defending && context.state != AIState::Retreating;
}

void AllyAidBehavior::execute(const AISnapshot& snapshot,
                              AIContext& context,
                              float delta_time,
                              std::vector<AICommand>& out_commands) {
  m_timer += delta_time;
  if (m_timer < k_aid_interval_seconds) {
    return;
  }
  m_timer = 0.0F;

  const auto pledged = pledged_defence(snapshot);
  const AllyCall* call =
      pledged.has_value() ? &*pledged : nearest_call(snapshot, context);
  if (call == nullptr) {
    return;
  }

  const std::unordered_set<Engine::Core::EntityID> wave(context.wave.members.begin(),
                                                        context.wave.members.end());
  const std::unordered_set<Engine::Core::EntityID> garrison(
      context.garrison_unit_ids.begin(), context.garrison_unit_ids.end());
  std::vector<const EntitySnapshot*> spare;
  for (const auto& entity : snapshot.friendly_units) {
    if (entity.is_building || entity.is_commander || entity.is_assault ||
        entity.health <= 0 || entity.engaged || !marches_with_the_army(entity) ||
        wave.contains(entity.id) || garrison.contains(entity.id) ||
        is_reserved_unit(entity.id, context) || is_harass_unit(entity.id, context)) {
      continue;
    }
    spare.push_back(&entity);
  }
  const int sent = std::max(
      k_aid_minimum, static_cast<int>(static_cast<float>(spare.size()) * k_aid_share));
  if (static_cast<int>(spare.size()) < k_aid_minimum) {
    return;
  }
  std::sort(spare.begin(), spare.end(), [&](const auto* a, const auto* b) {
    return distance_squared(a->pos_x, 0.0F, a->pos_z, call->pos_x, 0.0F, call->pos_z) <
           distance_squared(b->pos_x, 0.0F, b->pos_z, call->pos_x, 0.0F, call->pos_z);
  });
  std::vector<Engine::Core::EntityID> ids;
  for (int i = 0; i < sent && i < static_cast<int>(spare.size()); ++i) {
    ids.push_back(spare[static_cast<std::size_t>(i)]->id);
  }
  auto claimed = claim_units(ids,
                             get_priority(),
                             "ally_aid",
                             context,
                             snapshot.game_time,
                             k_aid_interval_seconds);
  if (claimed.empty()) {
    return;
  }
  AIFormationRequest formation_request;
  formation_request.player_id = context.player_id;
  formation_request.nation = context.nation;
  formation_request.anchor = QVector3D(call->pos_x, 0.0F, call->pos_z);
  formation_request.spacing = context.strategy_config.attack_formation_spacing;
  formation_request.intent = select_ai_intent(snapshot, context, false, false);
  AICommand move =
      move_to_slots(claimed, plan_ai_formation(formation_request, claimed, snapshot));
  if (move.units.empty()) {
    return;
  }
  move.owner = get_priority();
  out_commands.push_back(std::move(move));
}

} // namespace Game::Systems::AI
