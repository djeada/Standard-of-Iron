#include "render/entity/commander_weapon_specs.h"

#include "game/core/component_commander.h"
#include "game/core/entity.h"
#include "render/creature/humanoid/asset/humanoid_capabilities.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/equipment/humanoid_equipment_archetype.h"

namespace Render::GL {

auto commander_weapon_visual(const Engine::Core::Entity* entity,
                             CommanderWeaponHand hand) -> std::string_view {
  if (entity == nullptr || entity->registry() == nullptr) {
    return {};
  }
  const auto* equipment =
      entity->registry()->try_get<Engine::Core::CommanderEquipmentComponent>(
          entity->get_id());
  if (equipment == nullptr) {
    return {};
  }
  const auto& slot =
      hand == CommanderWeaponHand::Ranged ? equipment->ranged : equipment->melee;
  return slot.visual;
}

auto commander_draws_bow(const Engine::Core::Entity* entity,
                         bool attacking,
                         bool melee) -> bool {
  if (entity == nullptr || entity->registry() == nullptr) {
    return false;
  }
  const auto* registry = entity->registry();
  const auto id = entity->get_id();
  const auto* equipment =
      registry->try_get<Engine::Core::CommanderEquipmentComponent>(id);
  if (equipment == nullptr ||
      equipment->ranged.effect.family != Engine::Core::CombatAttackFamily::Bow) {
    return false;
  }
  if (attacking) {
    return !melee;
  }
  const auto* aim = registry->try_get<Engine::Core::RpgCommanderAimComponent>(id);
  return aim != nullptr && aim->stance_resolved &&
         aim->stance == Engine::Core::FpvWeaponStance::Bow;
}

void CommanderWeaponSpecs::configure(std::string_view debug_name,
                                     Render::Creature::ArchetypeId base_archetype,
                                     std::span<const EquipmentHandle> handles,
                                     std::size_t weapon_slot) {
  std::lock_guard lock(m_mutex);
  m_debug_name = std::string(debug_name);
  m_base_archetype = base_archetype;
  m_handles.assign(handles.begin(), handles.end());
  m_weapon_slot = weapon_slot;
  m_entries.clear();
}

auto CommanderWeaponSpecs::resolve(
    const Render::Creature::Pipeline::UnitVisualSpec& base, std::string_view visual_id)
    const noexcept -> const Render::Creature::Pipeline::UnitVisualSpec& {
  if (visual_id.empty() || m_weapon_slot >= m_handles.size()) {
    return base;
  }
  std::lock_guard lock(m_mutex);
  const std::string key(visual_id);
  if (auto it = m_entries.find(key); it != m_entries.end()) {
    return it->second != nullptr ? it->second->spec : base;
  }

  // A weapon the registry has never heard of, or the one already drawn,
  // keeps the body as it was authored.
  const auto& registry = EquipmentRegistry::instance();
  const EquipmentHandle handle =
      registry.has(EquipmentCategory::Weapon, key)
          ? registry.resolve_handle(EquipmentCategory::Weapon, key)
          : k_invalid_equipment_handle;
  if (handle == k_invalid_equipment_handle || handle == m_handles[m_weapon_slot]) {
    m_entries.emplace(key, nullptr);
    return base;
  }

  auto entry = std::make_unique<Entry>();
  entry->debug_name = m_debug_name + "/" + key;
  std::vector<EquipmentHandle> handles = m_handles;
  handles[m_weapon_slot] = handle;
  entry->spec = base;
  entry->spec.debug_name = entry->debug_name;
  entry->spec.archetype_id = resolve_humanoid_equipment_archetype(
      entry->debug_name, m_base_archetype, std::span<const EquipmentHandle>(handles));
  Render::Creature::allow_bake_on_first_use(entry->spec.archetype_id);
  entry->spec.capabilities =
      Render::Humanoid::resolve_humanoid_capabilities(entry->spec.archetype_id);
  const auto& spec = entry->spec;
  m_entries.emplace(key, std::move(entry));
  return spec;
}

} // namespace Render::GL
