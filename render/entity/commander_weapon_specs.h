#pragma once

#include <cstddef>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "render/creature/archetype_registry.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/equipment/equipment_registry.h"

namespace Engine::Core {
class Entity;
}

namespace Render::GL {

// Which of a commander's hands a renderer draws.
enum class CommanderWeaponHand : std::uint8_t {
  Melee,
  Ranged,
};

// The weapon a drawn commander holds, by render id, or empty when he holds
// the one his body was authored with (or is not a commander at all).
[[nodiscard]] auto
commander_weapon_visual(const Engine::Core::Entity* entity,
                        CommanderWeaponHand hand) -> std::string_view;

// Whether a body without a bow of its own is shooting or aiming one now.
[[nodiscard]] auto commander_draws_bow(const Engine::Core::Entity* entity,
                                       bool attacking,
                                       bool melee) -> bool;

// The visual specs of one renderer's body with each weapon a commander can
// hold in one slot. Built the first time a weapon is seen, then kept: the
// archetype a spec names lives as long as the renderer.
class CommanderWeaponSpecs {
public:
  CommanderWeaponSpecs() = default;

  // `handles` is the body's equipment as the base spec was built from it and
  // `weapon_slot` the index of the weapon in it.
  void configure(std::string_view debug_name,
                 Render::Creature::ArchetypeId base_archetype,
                 std::span<const EquipmentHandle> handles,
                 std::size_t weapon_slot);

  // `base` when `visual_id` is empty, unknown or the weapon the body already
  // holds; otherwise the same body holding that weapon.
  [[nodiscard]] auto resolve(const Render::Creature::Pipeline::UnitVisualSpec& base,
                             std::string_view visual_id) const noexcept
      -> const Render::Creature::Pipeline::UnitVisualSpec&;

private:
  struct Entry {
    std::string debug_name;
    Render::Creature::Pipeline::UnitVisualSpec spec;
  };

  std::string m_debug_name;
  Render::Creature::ArchetypeId m_base_archetype{Render::Creature::k_invalid_archetype};
  std::vector<EquipmentHandle> m_handles;
  std::size_t m_weapon_slot{0};
  mutable std::mutex m_mutex;
  mutable std::unordered_map<std::string, std::unique_ptr<Entry>> m_entries;
};

} // namespace Render::GL
