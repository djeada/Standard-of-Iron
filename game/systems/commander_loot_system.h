#pragma once

#include <QJsonObject>
#include <QVector3D>

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "../units/commander_weapon_catalog.h"
#include "game/core/system.h"

namespace Engine::Core {
using EntityID = std::uint64_t;
class World;
class Entity;
} // namespace Engine::Core

namespace Game::Systems {

class OwnerRegistry;

// Seconds an AI commander leaves a weapon lying before he will stoop for it, so
// a player who won a duel is not robbed of the spoils by a passing ally.
inline constexpr float k_loot_ai_patience_seconds = 8.0F;
// How long the burst of light lasts where a weapon was taken up.
inline constexpr float k_loot_pickup_flash_seconds = 0.9F;
// Seconds a shrine's weapon is kept for the side that broke the shrine.
inline constexpr float k_loot_shrine_reserve_seconds = 45.0F;

// Weapons off the commander's person: the ones a side carries in its pack and
// the ones lying on the field. A fallen commander leaves the very weapons he
// held; a broken Iron Sepulcher shrine gives up one from its loot table. Every
// weapon has a key naming where it came from, and a key is only ever in one
// place: a hand, a pack or the ground.
class CommanderLootSystem : public Engine::Core::System {
public:
  struct Services {
    OwnerRegistry& owners;
    // The match seed. Shrine loot is a pure function of it and the shrine's
    // key, so a reload cannot roll again.
    std::function<std::uint64_t()> match_seed;
  };

  struct CarriedWeapon {
    std::string item;
    std::string key;
    // Counts up with every weapon the side has taken; the HUD marks as new
    // whatever is above the last number it showed.
    std::uint32_t serial = 0;
  };

  struct Drop {
    std::uint32_t id = 0;
    std::string item;
    std::string key;
    QVector3D position;
    float age = 0.0F;
    // The side a shrine's weapon is kept for, and for how long.
    int reserved_owner = 0;
    float reserved_remaining = 0.0F;
    // The commander who put it down, until he has stepped away from it.
    Engine::Core::EntityID barred_commander = 0;
    // The side last told its pack was too full for this one.
    int refused_owner = 0;

    [[nodiscard]] auto reserved_for_other(int owner_id) const -> bool {
      return reserved_owner > 0 && reserved_remaining > 0.0F &&
             reserved_owner != owner_id;
    }
  };

  enum class TakeOutcome : std::uint8_t {
    Taken,
    NothingInReach,
    Kept,
    PackFull,
    NoCommander,
  };

  enum class EquipOutcome : std::uint8_t {
    Equipped,
    NotCarried,
    WrongBody,
    NoCommander,
  };

  explicit CommanderLootSystem(Services services);
  ~CommanderLootSystem() override;

  // Names the match in the keys of the weapons it mints: the mission id in a
  // mission, anything else in a skirmish. Clears nothing.
  void set_origin(std::string origin);
  [[nodiscard]] auto origin() const -> const std::string& { return m_origin; }
  void reset();

  void update(Engine::Core::World* world, float delta_time) override;

  [[nodiscard]] auto bag(int owner_id) const -> const std::vector<CarriedWeapon>&;
  [[nodiscard]] auto bag_is_full(int owner_id) const -> bool;
  [[nodiscard]] auto drops() const -> const std::vector<Drop>& { return m_drops; }
  [[nodiscard]] auto latest_serial(int owner_id) const -> std::uint32_t;
  [[nodiscard]] auto
  discarded_keys() const -> const std::set<std::string, std::less<>>& {
    return m_discarded;
  }

  // Puts a weapon straight into a side's pack: a mission reward, or the armoury
  // a campaign brings into its next mission. Refused when the key is already
  // somewhere in the match, and when the pack is full unless `over_capacity`.
  auto grant(Engine::Core::World& world,
             int owner_id,
             std::string_view item,
             std::string_view key,
             bool over_capacity = false) -> bool;

  // Leaves a weapon lying at a place of its own, which may be a roof. A key this
  // match has already seen is not laid out again.
  auto lay(std::string_view item, std::string_view key, const QVector3D& place) -> bool;
  [[nodiscard]] auto lies_on_the_ground(std::string_view key) const -> bool;

  // Swaps a carried weapon into the commander's hand; what he held goes into
  // the pack in its place.
  auto equip(Engine::Core::World& world,
             Engine::Core::Entity& commander,
             std::string_view key) -> EquipOutcome;

  // The commander takes up a weapon within reach: the one `key` names, or the
  // nearest when it is empty. A commander the player rides with takes weapons
  // only this way; every other commander takes them by walking over them.
  auto take(Engine::Core::World& world,
            Engine::Core::Entity& commander,
            std::string_view key) -> TakeOutcome;

  // Puts a carried weapon on the ground at the commander's feet.
  auto discard(Engine::Core::World& world,
               Engine::Core::Entity& commander,
               std::string_view key) -> bool;

  // A broken shrine gives up its weapon. Asked twice for the same shrine it
  // answers once.
  auto award_shrine_loot(Engine::Core::World& world,
                         std::string_view zone_id,
                         const QVector3D& shrine_position,
                         int beneficiary_owner) -> const Game::Units::WeaponDefinition*;

  // The weapon a shrine would give, without giving it.
  [[nodiscard]] auto
  shrine_loot(std::string_view zone_id) const -> const Game::Units::WeaponDefinition*;

  // Prefer a weapon the commander can take now. If none is within reach,
  // the HUD still shows the nearest distant or reserved weapon.
  [[nodiscard]] auto nearest_drop(const QVector3D& position,
                                  float radius,
                                  int owner_id = 0) const -> const Drop*;

  // The persisted record of grants survives swaps, drops and transfers.
  [[nodiscard]] auto was_issued(std::string_view key) const -> bool {
    return m_minted.contains(key);
  }

  // Enters a key that names no weapon, such as a cloak bought at a stall. False
  // when the match has seen it already.
  auto claim(std::string_view key) -> bool {
    return !key.empty() && m_minted.emplace(key).second;
  }

  // Whether a key is in a hand, a pack or on the ground anywhere in the match.
  [[nodiscard]] auto holds_key(const Engine::Core::World& world,
                               std::string_view key) const -> bool;

  void restore_state(Engine::Core::World* world, const QJsonObject& state);
  [[nodiscard]] auto serialize_state() const -> QJsonObject;

private:
  struct Pack {
    std::vector<CarriedWeapon> weapons;
    std::uint32_t next_serial = 1;
  };

  // Where a weapon was just taken up, for the burst of light; looks only, so
  // neither saved nor checkpointed.
  struct Pickup {
    QVector3D position;
    QVector3D tint;
    float age = 0.0F;
    Engine::Core::EntityID taker = 0;
    std::uint32_t seed = 0;
    std::string visual;
  };

  void drop_fallen(Engine::Core::World& world);
  void collect(Engine::Core::World& world, float delta_time);
  void age_pickups(float delta_time);
  // Moves a drop into a side's pack, tells the side, and lets an AI commander
  // draw it if it beats what he holds. Returns the drop after it.
  auto hand_over(Engine::Core::World& world,
                 std::vector<Drop>::iterator drop,
                 Engine::Core::Entity& taker,
                 int owner) -> std::vector<Drop>::iterator;
  void publish_render_views(Engine::Core::World& world) const;
  auto
  spawn_drop(std::string item, std::string key, const QVector3D& position) -> Drop&;
  auto mint_key(std::string base) -> std::string;
  void add_to_pack(int owner_id, std::string item, std::string key);
  void equip_if_better(Engine::Core::World& world,
                       Engine::Core::Entity& commander,
                       const CarriedWeapon& weapon);

  Services m_services;
  std::string m_origin = "match";
  std::map<int, Pack> m_packs;
  std::vector<Drop> m_drops;
  // Every key this match has minted, so a shrine or a body asked twice gives
  // once.
  std::set<std::string, std::less<>> m_minted;
  // Keys the player threw out and has not taken back, so a campaign forgets
  // them too.
  std::set<std::string, std::less<>> m_discarded;
  std::uint32_t m_next_drop_id = 1;
  std::vector<Pickup> m_pickups;
};

} // namespace Game::Systems
