#include "render/entity/archer_renderer_common.h"

#include <array>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/style_palette.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/entity/commander_weapon_specs.h"
#include "render/entity/nations/equipment_loadout_catalog.h"
#include "render/equipment/equipment_registry.h"
#include "render/equipment/humanoid_equipment_archetype.h"
#include "render/frame/palette.h"

namespace Render::GL {
namespace {

constexpr std::string_view k_default_style_key = "default";

using StyleRegistry = std::unordered_map<std::string, ArcherStyleConfig>;

auto style_registry() -> StyleRegistry& {
  static StyleRegistry styles;
  return styles;
}

auto resolve_style(std::string_view style_key) -> const ArcherStyleConfig& {
  auto& styles = style_registry();
  if (auto it = styles.find(std::string(style_key)); it != styles.end()) {
    return it->second;
  }
  if (auto fallback = styles.find(std::string(k_default_style_key));
      fallback != styles.end()) {
    return fallback->second;
  }
  static const ArcherStyleConfig default_style{};
  return default_style;
}

} // namespace

auto archer_base_archetype(std::string_view name) -> Render::Creature::ArchetypeId {
  using Render::Creature::AnimationStateId;
  using Render::Creature::ArchetypeDescriptor;
  using Render::Creature::ArchetypeRegistry;

  static std::mutex mutex;
  static std::unordered_map<std::string, Render::Creature::ArchetypeId> cache;
  std::lock_guard lock(mutex);
  const std::string debug_name(name);
  if (auto it = cache.find(debug_name); it != cache.end()) {
    return it->second;
  }

  auto& registry = ArchetypeRegistry::instance();
  auto const* base_desc = registry.get(ArchetypeRegistry::k_humanoid_base);
  if (base_desc == nullptr) {
    return Render::Creature::k_invalid_archetype;
  }

  ArchetypeDescriptor desc = *base_desc;
  desc.debug_name = debug_name;
  desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::Idle)] =
      Render::Creature::k_humanoid_idle_bow_rest_clip;
  desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::Walk)] =
      Render::Creature::k_humanoid_walk_bow_clip;
  desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::Run)] =
      Render::Creature::k_humanoid_run_bow_clip;
  desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::WalkStrafeLeft)] =
      Render::Creature::k_humanoid_walk_strafe_left_bow_clip;
  desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::WalkStrafeRight)] =
      Render::Creature::k_humanoid_walk_strafe_right_bow_clip;
  desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::RunStrafeLeft)] =
      Render::Creature::k_humanoid_run_strafe_left_bow_clip;
  desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::RunStrafeRight)] =
      Render::Creature::k_humanoid_run_strafe_right_bow_clip;
  desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::Hold)] =
      Render::Creature::k_humanoid_hold_bow_clip;
  desc.bpat_clip[static_cast<std::size_t>(AnimationStateId::AttackRanged)] =
      Render::Creature::k_humanoid_hold_bow_clip;
  const auto archetype_id = registry.register_archetype(desc);
  cache.emplace(debug_name, archetype_id);
  return archetype_id;
}

namespace {

auto loadout_handle_for_slot(const Nation::ResolvedEquipmentLoadout& loadout,
                             ArcherLoadoutSlot slot) -> EquipmentHandle {
  switch (slot) {
  case ArcherLoadoutSlot::Helmet:
    return loadout.helmet_handle;
  case ArcherLoadoutSlot::Greaves:
    return loadout.greaves_handle;
  case ArcherLoadoutSlot::Quiver:
    return loadout.quiver_handle;
  case ArcherLoadoutSlot::Armor:
    return loadout.armor_handle;
  case ArcherLoadoutSlot::Bow:
    return loadout.bow_handle;
  case ArcherLoadoutSlot::Cloak:
    return loadout.cloak_handle;
  case ArcherLoadoutSlot::Shoulder:
    return loadout.shoulder_handle;
  }
  return k_invalid_equipment_handle;
}

class ArcherRenderer final : public HumanoidRendererBase {
public:
  ArcherRenderer(const ArcherRendererProfile& profile,
                 std::string_view renderer_key,
                 std::string_view style_key,
                 Render::Creature::Pipeline::CreatureAssetId creature_asset_id,
                 Render::Humanoid::HumanoidPosePolicy pose_policy)
      : m_profile(profile)
      , m_renderer_key(renderer_key)
      , m_style_key(style_key)
      , m_creature_asset_id(creature_asset_id)
      , m_pose_policy(pose_policy)
      , m_base_archetype(archer_base_archetype(profile.base_debug_name)) {
    set_visual_spec(build_visual_spec());
    build_melee_visual_spec();
    configure_commander_weapons();
  }

  [[nodiscard]] auto secondary_visual_spec() const noexcept
      -> const Render::Creature::Pipeline::UnitVisualSpec* override {
    return m_has_melee_visual_spec ? &m_melee_visual_spec : nullptr;
  }

  // A commander draws the bow and the blade he holds, not the ones he was
  // painted with.
  [[nodiscard]] auto visual_spec_for_context(const DrawContext& ctx,
                                             const AnimationInputs& anim) const noexcept
      -> const Render::Creature::Pipeline::UnitVisualSpec& override {
    const auto& spec = authored_spec_for_context(ctx, anim);
    if (!m_is_commander) {
      return spec;
    }
    if (&spec == &m_melee_visual_spec) {
      return m_blade_weapons.resolve(
          spec, ctx.entity, CommanderWeaponHand::Melee, anim);
    }
    return m_bow_weapons.resolve(spec, ctx.entity, CommanderWeaponHand::Ranged, anim);
  }

  [[nodiscard]] auto authored_spec_for_context(const DrawContext& ctx,
                                               const AnimationInputs& anim)
      const noexcept -> const Render::Creature::Pipeline::UnitVisualSpec& {
    if (!m_has_melee_visual_spec) {
      return visual_spec();
    }
    if (anim.is_attacking) {
      return anim.is_melee ? m_melee_visual_spec : visual_spec();
    }
    if (ctx.entity != nullptr && ctx.entity->registry() != nullptr) {
      auto const* reg = ctx.entity->registry();
      auto const id = ctx.entity->get_id();
      if (auto const* aim = reg->try_get<Engine::Core::RpgCommanderAimComponent>(id);
          aim != nullptr && aim->stance_resolved) {
        return aim->stance == Engine::Core::FpvWeaponStance::Melee ? m_melee_visual_spec
                                                                   : visual_spec();
      }
      if (auto const* guard = reg->try_get<Engine::Core::CommanderGuardComponent>(id);
          guard != nullptr && guard->active) {
        return m_melee_visual_spec;
      }
      if (auto const* attack = reg->try_get<Engine::Core::AttackComponent>(id);
          attack != nullptr &&
          (attack->in_melee_lock ||
           attack->current_mode == Engine::Core::AttackComponent::CombatMode::Melee)) {
        return m_melee_visual_spec;
      }
    }
    if (anim.is_melee || anim.is_guarding || anim.is_in_melee_lock) {
      return m_melee_visual_spec;
    }
    return visual_spec();
  }

  void adjust_variation(const DrawContext&,
                        uint32_t,
                        VariationParams& variation) const override {
    variation.height_scale *= m_profile.variation.height_scale;
    variation.bulk_scale *= m_profile.variation.bulk_scale;
    variation.stance_width *= m_profile.variation.stance_width;
    variation.arm_swing_amp *= m_profile.variation.arm_swing_amp;
  }

  auto get_hold_kneel_depth() const -> float override {
    return m_profile.kneel_depth_multiplier;
  }

  auto build_visual_spec() const -> Render::Creature::Pipeline::UnitVisualSpec {
    using namespace Render::Creature::Pipeline;

    const auto loadout = Render::GL::Nation::resolve_equipment_loadout(m_renderer_key);
    std::array<EquipmentHandle, 7> handles{};
    for (std::size_t i = 0; i < m_profile.loadout_slot_count; ++i) {
      handles[i] = loadout_handle_for_slot(loadout, m_profile.loadout_slots[i]);
    }

    UnitVisualSpec spec{};
    spec.kind = CreatureKind::Humanoid;
    spec.debug_name = m_renderer_key;
    spec.scaling = m_profile.proportion_profile.as_pipeline_scaling();
    spec.archetype_id = resolve_humanoid_equipment_archetype(
        m_renderer_key,
        m_base_archetype,
        std::span<const EquipmentHandle>(handles.data(), m_profile.loadout_slot_count));
    spec.creature_asset_id = m_creature_asset_id;
    spec.animation_manifest.melee_clip_for_variant =
        &Animation::humanoid_archer_melee_clip;
    spec.animation_manifest.pose_policy = m_pose_policy;
    return spec;
  }

  void get_variant(const DrawContext& ctx,
                   uint32_t seed,
                   HumanoidVariant& variant) const override {
    QVector3D const team_tint = resolve_team_tint(ctx);
    variant.palette = make_humanoid_palette(team_tint, seed);
    apply_palette_overrides(resolve_style(m_style_key), team_tint, variant);

    if (m_profile.apply_carthage_variant_traits) {
      auto next_rand = [](uint32_t& s) -> float {
        s = s * 1664525U + 1013904223U;
        return float(s & 0x7FFFFFU) / float(0x7FFFFFU);
      };

      uint32_t beard_seed = seed ^ 0xBEAD01U;
      variant.facial_hair.style = FacialHairStyle::None;
      variant.muscularity = 0.95F + next_rand(beard_seed) * 0.25F;
      variant.scarring = next_rand(beard_seed) * 0.30F;
      variant.weathering = 0.40F + next_rand(beard_seed) * 0.40F;
    }
    Humanoid::apply_commander_palette(m_renderer_key, team_tint, variant.palette);
    if (m_facial_hair.has_value()) {
      variant.facial_hair = *m_facial_hair;
    }
  }

  void append_companion_preparation(
      const DrawContext&,
      const HumanoidVariant&,
      const HumanoidPose&,
      const HumanoidAnimationContext&,
      std::uint32_t,
      Render::Creature::CreatureLOD,
      const Render::Creature::Pipeline::HumanoidAnimationSelection*,
      Render::Creature::Pipeline::CreaturePreparationResult&) const override {}

private:
  const ArcherRendererProfile& m_profile;
  std::string_view m_renderer_key;
  std::optional<FacialHairParams> m_facial_hair{
      Render::GL::Nation::resolve_equipment_loadout(m_renderer_key).ids.facial_hair};
  std::string_view m_style_key;
  Render::Creature::Pipeline::CreatureAssetId m_creature_asset_id;
  Render::Humanoid::HumanoidPosePolicy m_pose_policy{
      Render::Humanoid::HumanoidPosePolicy::None};
  Render::Creature::ArchetypeId m_base_archetype{Render::Creature::k_invalid_archetype};
  std::string m_melee_debug_name;
  Render::Creature::Pipeline::UnitVisualSpec m_melee_visual_spec{};
  bool m_has_melee_visual_spec{false};
  bool m_is_commander{false};
  CommanderWeaponSpecs m_bow_weapons;
  CommanderWeaponSpecs m_blade_weapons;

  void configure_commander_weapons() {
    m_is_commander = m_renderer_key.find("/commanders/") != std::string_view::npos;
    if (!m_is_commander) {
      return;
    }
    const auto loadout = Render::GL::Nation::resolve_equipment_loadout(m_renderer_key);
    std::array<EquipmentHandle, 7> bow_handles{};
    std::array<EquipmentHandle, 7> blade_handles{};
    std::size_t weapon_slot = m_profile.loadout_slot_count;
    for (std::size_t i = 0; i < m_profile.loadout_slot_count; ++i) {
      const auto slot = m_profile.loadout_slots[i];
      bow_handles[i] = loadout_handle_for_slot(loadout, slot);
      blade_handles[i] =
          slot == ArcherLoadoutSlot::Bow ? loadout.sword_handle : bow_handles[i];
      if (slot == ArcherLoadoutSlot::Bow) {
        weapon_slot = i;
      }
    }
    const auto count = m_profile.loadout_slot_count;
    m_bow_weapons.configure(m_renderer_key,
                            m_base_archetype,
                            std::span<const EquipmentHandle>(bow_handles.data(), count),
                            weapon_slot);
    if (m_has_melee_visual_spec) {
      m_blade_weapons.configure(
          m_melee_debug_name,
          Render::Creature::ArchetypeRegistry::k_humanoid_base,
          std::span<const EquipmentHandle>(blade_handles.data(), count),
          weapon_slot);
    }
  }

  void build_melee_visual_spec() {
    using namespace Render::Creature::Pipeline;

    const auto loadout = Render::GL::Nation::resolve_equipment_loadout(m_renderer_key);
    if (loadout.sword_handle == k_invalid_equipment_handle) {
      return;
    }

    std::array<EquipmentHandle, 7> handles{};
    for (std::size_t i = 0; i < m_profile.loadout_slot_count; ++i) {
      const auto slot = m_profile.loadout_slots[i];
      handles[i] = slot == ArcherLoadoutSlot::Bow
                       ? loadout.sword_handle
                       : loadout_handle_for_slot(loadout, slot);
    }

    m_melee_debug_name = std::string(m_renderer_key) + "/blade";
    UnitVisualSpec spec{};
    spec.kind = CreatureKind::Humanoid;
    spec.debug_name = m_melee_debug_name;
    spec.scaling = m_profile.proportion_profile.as_pipeline_scaling();
    spec.archetype_id = resolve_humanoid_equipment_archetype(
        m_melee_debug_name,
        Render::Creature::ArchetypeRegistry::k_humanoid_base,
        std::span<const EquipmentHandle>(handles.data(), m_profile.loadout_slot_count));
    spec.creature_asset_id = m_creature_asset_id == k_skeleton_humanoid_asset
                                 ? m_creature_asset_id
                                 : k_humanoid_sword_asset;
    spec.capabilities =
        Render::Humanoid::resolve_humanoid_capabilities(spec.archetype_id);
    spec.animation_manifest.pose_policy = m_pose_policy;
    m_melee_visual_spec = std::move(spec);
    m_has_melee_visual_spec = true;
  }

  void apply_palette_overrides(const ArcherStyleConfig& style,
                               const QVector3D& team_tint,
                               HumanoidVariant& variant) const {
    if (m_profile.apply_skin_override && style.skin_color) {
      variant.palette.skin = Humanoid::saturate_color(*style.skin_color);
    }
    Humanoid::apply_uniform_palette(variant.palette, style, team_tint);
  }
};

} // namespace

void register_archer_style(std::string_view style_key, const ArcherStyleConfig& style) {
  style_registry()[std::string(style_key)] = style;
}

void register_archer_styles(std::span<const ArcherStyleRegistration> styles) {
  for (const auto& style : styles) {
    register_archer_style(style.key, style.style);
  }
}

void register_archer_renderer_profile(
    EntityRendererRegistry& registry,
    const ArcherRendererProfile& profile,
    std::span<const ArcherRendererRegistration> renderers) {
  if (profile.ensure_styles_registered != nullptr) {
    profile.ensure_styles_registered();
  }

  for (const auto& renderer : renderers) {
    auto renderer_instance =
        std::make_shared<ArcherRenderer>(profile,
                                         renderer.renderer_key,
                                         renderer.style_key,
                                         renderer.creature_asset_id,
                                         renderer.pose_policy);
    register_humanoid_renderer(
        registry, std::string(renderer.renderer_key), renderer_instance);
  }
}

} // namespace Render::GL
