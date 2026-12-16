#include "app/commander/commander_battle_orders.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <vector>

#include "game/command/command.h"
#include "game/command/command_queue.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/combat_system/target_rules.h"
#include "game/systems/movement/order_service.h"
#include "game/units/spawn_type.h"

namespace App::Commander {
namespace {

constexpr float k_degrees_to_radians = 0.017453292519943295F;
// "Form on me": ranks open this far behind the commander, men this far apart.
constexpr float k_form_distance_behind = 5.0F;
constexpr float k_form_squad_spacing = 3.6F;
constexpr float k_form_rank_spacing = 4.2F;
constexpr int k_form_rank_width = 6;
// "Charge" with nothing locked sweeps this far ahead; "Advance" walks less far.
constexpr float k_charge_distance = 24.0F;
constexpr float k_advance_distance = 14.0F;

struct NearbySquad {
  Engine::Core::EntityID id = 0;
  QVector3D position;
  float lateral = 0.0F;
  bool can_hold = false;
  bool holding = false;
  bool guarding = false;
};

auto nearby_squads(Engine::Core::World& world,
                   Engine::Core::EntityID commander_id,
                   const QVector3D& origin,
                   const QVector3D& right,
                   int owner_id) -> std::vector<NearbySquad> {
  std::vector<NearbySquad> out;
  constexpr float reach_sq = k_battle_order_reach * k_battle_order_reach;
  for (auto [id, unit] : world.view<Engine::Core::UnitComponent>()) {
    if (id == commander_id || unit.owner_id != owner_id || unit.health <= 0 ||
        !Game::Units::is_combatant_spawn(unit.spawn_type)) {
      continue;
    }
    if (world.try_get<Engine::Core::CommanderComponent>(id) != nullptr) {
      continue;
    }
    const auto* transform = world.try_get<Engine::Core::TransformComponent>(id);
    if (transform == nullptr) {
      continue;
    }
    const QVector3D position(transform->position.x, 0.0F, transform->position.z);
    const QVector3D offset = position - origin;
    if (offset.lengthSquared() > reach_sq) {
      continue;
    }
    NearbySquad squad;
    squad.id = id;
    squad.position = position;
    squad.lateral = QVector3D::dotProduct(offset, right);
    squad.can_hold = Game::Units::can_use_hold_mode(unit.spawn_type);
    if (const auto* hold = world.try_get<Engine::Core::HoldModeComponent>(id)) {
      squad.holding = hold->active;
    }
    if (const auto* guard = world.try_get<Engine::Core::GuardModeComponent>(id)) {
      squad.guarding = guard->active;
    }
    out.push_back(squad);
  }
  // Left to right across the commander's front, so nobody crosses a neighbour.
  std::sort(out.begin(), out.end(), [](const NearbySquad& a, const NearbySquad& b) {
    return a.lateral < b.lateral;
  });
  return out;
}

auto ids_of(const std::vector<NearbySquad>& squads)
    -> std::vector<Engine::Core::EntityID> {
  std::vector<Engine::Core::EntityID> ids;
  ids.reserve(squads.size());
  for (const auto& squad : squads) {
    ids.push_back(squad.id);
  }
  return ids;
}

void release_stances(Engine::Core::World& world,
                     int owner_id,
                     const std::vector<NearbySquad>& squads) {
  Game::Command::SetHold unhold{.active = false};
  Game::Command::SetGuard unguard{.active = false};
  for (const auto& squad : squads) {
    if (squad.holding) {
      unhold.units.push_back(squad.id);
    }
    if (squad.guarding) {
      unguard.units.push_back(squad.id);
    }
  }
  if (!unhold.units.empty()) {
    (void)Game::Command::submit(
        world, Game::Command::Source::LocalPlayer, owner_id, std::move(unhold));
  }
  if (!unguard.units.empty()) {
    (void)Game::Command::submit(
        world, Game::Command::Source::LocalPlayer, owner_id, std::move(unguard));
  }
}

void move_all(Engine::Core::World& world,
              int owner_id,
              const std::vector<NearbySquad>& squads,
              const std::vector<QVector3D>& targets,
              Game::Systems::MoveOrderKind kind) {
  Game::Command::Move move;
  move.units = ids_of(squads);
  move.targets = targets;
  move.kind = kind;
  (void)Game::Command::submit(
      world, Game::Command::Source::LocalPlayer, owner_id, std::move(move));
}

auto valid_enemy_target(Engine::Core::World& world,
                        int owner_id,
                        Engine::Core::EntityID target) -> bool {
  if (target == 0) {
    return false;
  }
  auto* entity = world.get_entity(target);
  if (entity == nullptr) {
    return false;
  }
  return Game::Systems::Combat::evaluate_target(
             Game::Session::session_for(world).owners(),
             owner_id,
             entity,
             {.intent = Game::Systems::Combat::EngagementIntent::Ordered,
              .allow_buildings = true}) == Game::Systems::Combat::TargetRefusal::None;
}

struct OrderFrame {
  QVector3D origin;
  QVector3D forward;
  QVector3D right;
};

void order_form_on_me(Engine::Core::World& world,
                      int owner_id,
                      const OrderFrame& frame,
                      const std::vector<NearbySquad>& squads) {
  release_stances(world, owner_id, squads);
  std::vector<QVector3D> targets;
  targets.reserve(squads.size());
  const int count = static_cast<int>(squads.size());
  for (int i = 0; i < count; ++i) {
    const int rank = i / k_form_rank_width;
    const int in_rank = std::min(k_form_rank_width, count - rank * k_form_rank_width);
    const float file = static_cast<float>(i % k_form_rank_width) -
                       (static_cast<float>(in_rank) - 1.0F) * 0.5F;
    const float behind =
        k_form_distance_behind + static_cast<float>(rank) * k_form_rank_spacing;
    targets.push_back(frame.origin - frame.forward * behind +
                      frame.right * (file * k_form_squad_spacing));
  }
  move_all(world, owner_id, squads, targets, Game::Systems::MoveOrderKind::PlayerMove);
}

auto order_charge(Engine::Core::World& world,
                  int owner_id,
                  const OrderFrame& frame,
                  const std::vector<NearbySquad>& squads,
                  Engine::Core::EntityID target) -> bool {
  release_stances(world, owner_id, squads);
  if (valid_enemy_target(world, owner_id, target)) {
    Game::Command::AttackTarget attack;
    attack.units = ids_of(squads);
    attack.target = target;
    attack.should_chase = true;
    (void)Game::Command::submit(
        world, Game::Command::Source::LocalPlayer, owner_id, std::move(attack));
    return true;
  }
  std::vector<QVector3D> targets;
  targets.reserve(squads.size());
  for (const auto& squad : squads) {
    // Keep each squad's place across the front while the line surges ahead.
    targets.push_back(frame.origin + frame.forward * k_charge_distance +
                      frame.right * squad.lateral);
  }
  move_all(world, owner_id, squads, targets, Game::Systems::MoveOrderKind::AttackMove);
  return false;
}

void order_hold(Engine::Core::World& world,
                int owner_id,
                const std::vector<NearbySquad>& squads) {
  Game::Command::Stop stop;
  Game::Command::SetHold hold{.active = true};
  Game::Command::SetGuard guard{.active = true};
  for (const auto& squad : squads) {
    stop.units.push_back(squad.id);
    if (squad.can_hold) {
      hold.units.push_back(squad.id);
    } else {
      guard.units.push_back(squad.id);
    }
  }
  (void)Game::Command::submit(
      world, Game::Command::Source::LocalPlayer, owner_id, std::move(stop));
  if (!hold.units.empty()) {
    (void)Game::Command::submit(
        world, Game::Command::Source::LocalPlayer, owner_id, std::move(hold));
  }
  if (!guard.units.empty()) {
    (void)Game::Command::submit(
        world, Game::Command::Source::LocalPlayer, owner_id, std::move(guard));
  }
}

void order_advance(Engine::Core::World& world,
                   int owner_id,
                   const OrderFrame& frame,
                   const std::vector<NearbySquad>& squads) {
  release_stances(world, owner_id, squads);
  std::vector<QVector3D> targets;
  targets.reserve(squads.size());
  for (const auto& squad : squads) {
    // Squads behind the commander first catch up with him, then go on.
    const float ahead =
        QVector3D::dotProduct(squad.position - frame.origin, frame.forward);
    targets.push_back(squad.position +
                      frame.forward * (k_advance_distance + std::max(0.0F, -ahead)));
  }
  move_all(world, owner_id, squads, targets, Game::Systems::MoveOrderKind::AttackMove);
}

} // namespace

auto parse_battle_order(const QString& id) -> std::optional<BattleOrder> {
  const QString key = id.trimmed().toLower();
  if (key == QStringLiteral("follow") || key == QStringLiteral("form_on_me")) {
    return BattleOrder::FormOnMe;
  }
  if (key == QStringLiteral("charge")) {
    return BattleOrder::Charge;
  }
  if (key == QStringLiteral("hold")) {
    return BattleOrder::Hold;
  }
  if (key == QStringLiteral("advance") || key == QStringLiteral("engage")) {
    return BattleOrder::Advance;
  }
  return std::nullopt;
}

auto issue_battle_order(Engine::Core::World& world,
                        Engine::Core::Entity& commander,
                        int owner_id,
                        BattleOrder order,
                        float view_yaw_degrees,
                        Engine::Core::EntityID target) -> BattleOrderResult {
  BattleOrderResult result;
  const auto* transform =
      world.try_get<Engine::Core::TransformComponent>(commander.get_id());
  if (transform == nullptr ||
      Game::Session::SessionContext::for_world(world) == nullptr) {
    return result;
  }
  const float yaw = view_yaw_degrees * k_degrees_to_radians;
  const OrderFrame frame{
      .origin = QVector3D(transform->position.x, 0.0F, transform->position.z),
      .forward = QVector3D(std::sin(yaw), 0.0F, std::cos(yaw)),
      .right = QVector3D(std::cos(yaw), 0.0F, -std::sin(yaw))};

  const auto squads =
      nearby_squads(world, commander.get_id(), frame.origin, frame.right, owner_id);
  if (squads.empty()) {
    return result;
  }
  result.squads = static_cast<int>(squads.size());

  switch (order) {
  case BattleOrder::FormOnMe:
    order_form_on_me(world, owner_id, frame, squads);
    break;
  case BattleOrder::Charge:
    result.aimed_at_target = order_charge(world, owner_id, frame, squads, target);
    break;
  case BattleOrder::Hold:
    order_hold(world, owner_id, squads);
    break;
  case BattleOrder::Advance:
    order_advance(world, owner_id, frame, squads);
    break;
  }
  return result;
}

} // namespace App::Commander
