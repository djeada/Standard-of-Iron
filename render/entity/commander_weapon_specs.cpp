#include "render/entity/commander_weapon_specs.h"

#include "animation/clip_manifest.h"
#include "game/core/component_commander.h"
#include "game/core/entity.h"
#include "render/creature/humanoid/asset/humanoid_capabilities.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/entity/archer_renderer_common.h"
#include "render/equipment/humanoid_equipment_archetype.h"
#include "render/equipment/slung_equipment.h"

namespace Render::GL {

namespace {

// The weapon he holds, by render id, or empty when it is the one his body was
// authored with (or he is not a commander at all).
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

} // namespace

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
    const Render::Creature::Pipeline::UnitVisualSpec& base,
    const Engine::Core::Entity* entity,
    CommanderWeaponHand hand,
    const AnimationInputs& anim) const noexcept
    -> const Render::Creature::Pipeline::UnitVisualSpec& {
  const std::string weapon(commander_weapon_visual(entity, hand));
  const bool slung = anim.weapons_slung;
  if (weapon.empty() && !slung) {
    return base;
  }
  std::lock_guard lock(m_mutex);
  const std::string key = slung ? weapon + "/slung" : weapon;
  if (auto it = m_entries.find(key); it != m_entries.end()) {
    return it->second != nullptr ? it->second->spec : base;
  }

  // A weapon the registry has never heard of, or the one already drawn,
  // keeps the body as it was authored.
  const auto& registry = EquipmentRegistry::instance();
  const EquipmentHandle handle =
      registry.has(EquipmentCategory::Weapon, weapon)
          ? registry.resolve_handle(EquipmentCategory::Weapon, weapon)
          : k_invalid_equipment_handle;
  const bool rearmed = m_weapon_slot < m_handles.size() &&
                       handle != k_invalid_equipment_handle &&
                       handle != m_handles[m_weapon_slot];
  if (!rearmed && !slung) {
    m_entries.emplace(key, nullptr);
    return base;
  }

  auto entry = std::make_unique<Entry>();
  entry->debug_name = m_debug_name + "/" + key;
  entry->spec = base;
  entry->spec.debug_name = entry->debug_name;
  auto& body = entry->spec.archetype_id;
  if (rearmed) {
    std::vector<EquipmentHandle> handles = m_handles;
    handles[m_weapon_slot] = handle;
    // A swordsman or spearman switching to a bow needs the archer's
    // carrying and kneeling clips as well as the new equipment.
    auto const stance =
        hand == CommanderWeaponHand::Ranged &&
                m_base_archetype == Render::Creature::ArchetypeRegistry::k_humanoid_base
            ? archer_base_archetype("commander_bow")
            : m_base_archetype;
    body = resolve_humanoid_equipment_archetype(
        entry->debug_name, stance, std::span<const EquipmentHandle>(handles));
  }
  if (slung) {
    body = sling_hand_equipment(entry->debug_name, body);
  }
  Render::Creature::allow_bake_on_first_use(body);
  entry->spec.capabilities = Render::Humanoid::resolve_humanoid_capabilities(body);
  const auto& spec = entry->spec;
  m_entries.emplace(key, std::move(entry));
  return spec;
}

} // namespace Render::GL
