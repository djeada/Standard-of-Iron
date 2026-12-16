#pragma once

#include <QString>

#include <cstdint>
#include <optional>

namespace Engine::Core {
class Entity;
class World;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace App::Commander {

// Shouted orders a commander gives to the squads around him while the player
// fights in third person: the RTS orders, aimed from where he stands.
enum class BattleOrder : std::uint8_t {
  FormOnMe,
  Charge,
  Hold,
  Advance
};

// Squads further than this from the commander do not hear the shout.
inline constexpr float k_battle_order_reach = 26.0F;

struct BattleOrderResult {
  int squads = 0;
  bool aimed_at_target = false;
};

[[nodiscard]] auto parse_battle_order(const QString& id) -> std::optional<BattleOrder>;

// Submits the order through the command log (so replays and multiplayer see it)
// for every living fighting squad of `owner_id` within reach of `commander`.
// `view_yaw_degrees` is the commander camera's heading; `target` the locked or
// focused enemy, or 0.
auto issue_battle_order(Engine::Core::World& world,
                        Engine::Core::Entity& commander,
                        int owner_id,
                        BattleOrder order,
                        float view_yaw_degrees,
                        Engine::Core::EntityID target) -> BattleOrderResult;

} // namespace App::Commander
