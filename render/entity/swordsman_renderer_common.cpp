#include "render/entity/swordsman_renderer_common.h"

#include <array>
#include <memory>
#include <string>
#include <unordered_map>

#include "game/core/component_core.h"
#include "game/systems/nation_id.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/asset/facial_hair_catalog.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/style_palette.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/entity/commander_weapon_specs.h"
#include "render/entity/nations/equipment_loadout_catalog.h"
#include "render/equipment/equipment_registry.h"
#include "render/equipment/humanoid_equipment_archetype.h"
#include "render/frame/palette.h"

namespace Render::GL {
namespace {

constexpr std::string_view k_default_style_key = "default";

using StyleRegistry = std::unordered_map<std::string, SwordsmanStyleConfig>;

auto style_registry() -> StyleRegistry& {
  static StyleRegistry styles;
  return styles;
}

auto resolve_style(const DrawContext& ctx) -> const SwordsmanStyleConfig& {
  auto& styles = style_registry();
  std::string nation_id;
  if (ctx.entity != nullptr) {
    if (auto* unit = ctx.entity->get_component<Engine::Core::UnitComponent>()) {
      nation_id = Game::Systems::nation_id_to_string(unit->nation_id);
    }
  }
  if (!nation_id.empty()) {
    if (auto it = styles.find(nation_id); it != styles.end()) {
      return it->second;
    }
  }
  if (auto it_default = styles.find(std::string(k_default_style_key));
      it_default != styles.end()) {
    return it_default->second;
  }
  static const SwordsmanStyleConfig empty{};
  return empty;
}

auto loadout_handle_for_slot(const Nation::ResolvedEquipmentLoadout& loadout,
                             SwordsmanLoadoutSlot slot) -> EquipmentHandle {
  switch (slot) {
  case SwordsmanLoadoutSlot::Helmet:
    return loadout.helmet_handle;
  case SwordsmanLoadoutSlot::Greaves:
    return loadout.greaves_handle;
  case SwordsmanLoadoutSlot::Shoulder:
    return loadout.shoulder_handle;
  case SwordsmanLoadoutSlot::Shield:
    return loadout.shield_handle;
  case SwordsmanLoadoutSlot::Armor:
    return loadout.armor_handle;
  case SwordsmanLoadoutSlot::Sword:
    return loadout.sword_handle;
  case SwordsmanLoadoutSlot::Cloak:
    return loadout.cloak_handle;
  }
  return k_invalid_equipment_handle;
}

class SwordsmanRenderer final : public HumanoidRendererBase {
public:
  SwordsmanRenderer(const SwordsmanRendererProfile& profile,
                    std::string_view renderer_key,
                    Render::Creature::Pipeline::CreatureAssetId creature_asset_id,
                    Render::Humanoid::HumanoidPosePolicy pose_policy)
      : m_profile(profile)
      , m_renderer_key(renderer_key)
      , m_creature_asset_id(creature_asset_id)
      , m_pose_policy(pose_policy) {
    set_visual_spec(build_visual_spec());
    configure_commander_weapons();
  }

  // A commander draws the sword he holds, not the one he was painted with.
  [[nodiscard]] auto visual_spec_for_context(const DrawContext& ctx,
                                             const AnimationInputs& anim) const noexcept
      -> const Render::Creature::Pipeline::UnitVisualSpec& override {
    if (!m_is_commander) {
      return visual_spec();
    }
    if (commander_draws_bow(ctx.entity, anim.is_attacking, anim.is_melee)) {
      return m_bows.resolve(
          visual_spec(), ctx.entity, CommanderWeaponHand::Ranged, anim);
    }
    return m_weapons.resolve(
        visual_spec(), ctx.entity, CommanderWeaponHand::Melee, anim);
  }

  void adjust_variation(const DrawContext&,
                        uint32_t,
                        VariationParams& variation) const override {
    variation.bulk_scale *= m_profile.variation.bulk_scale;
    variation.stance_width *= m_profile.variation.stance_width;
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
    auto const base_archetype = Render::Humanoid::body_variant_archetype(
        Render::Creature::ArchetypeRegistry::k_humanoid_base, m_profile.body_variant);
    spec.archetype_id = resolve_humanoid_equipment_archetype(
        m_renderer_key,
        base_archetype,
        std::span<const EquipmentHandle>(handles.data(), m_profile.loadout_slot_count));
    spec.creature_asset_id = m_creature_asset_id;
    spec.animation_manifest.pose_policy = m_pose_policy;
    return spec;
  }

  void get_variant(const DrawContext& ctx,
                   uint32_t seed,
                   HumanoidVariant& variant) const override {
    QVector3D const team_tint = resolve_team_tint(ctx);
    variant.palette = make_humanoid_palette(team_tint, seed);
    apply_palette_overrides(resolve_style(ctx), team_tint, variant);
    Humanoid::apply_commander_palette(m_renderer_key, team_tint, variant.palette);
    if (m_profile.body_variant == Render::Humanoid::HumanoidBodyVariant::Woman) {
      variant.feminine_body = true;
      // Scalp and facial hair share the same material, even for a clean face.
      variant.facial_hair.color = {0.22F, 0.112F, 0.061F};
      variant.facial_hair.style = FacialHairStyle::None;
      variant.facial_hair.coverage = 0.0F;
    } else if (m_facial_hair.has_value()) {
      variant.facial_hair = *m_facial_hair;
    }
  }

private:
  const SwordsmanRendererProfile& m_profile;
  std::string_view m_renderer_key;
  std::optional<FacialHairParams> m_facial_hair{
      Render::GL::Nation::resolve_equipment_loadout(m_renderer_key).ids.facial_hair};
  Render::Creature::Pipeline::CreatureAssetId m_creature_asset_id;
  Render::Humanoid::HumanoidPosePolicy m_pose_policy{
      Render::Humanoid::HumanoidPosePolicy::None};
  bool m_is_commander{false};
  CommanderWeaponSpecs m_weapons;
  CommanderWeaponSpecs m_bows;

  void configure_commander_weapons() {
    m_is_commander = m_renderer_key.find("/commanders/") != std::string_view::npos;
    if (!m_is_commander) {
      return;
    }
    const auto loadout = Render::GL::Nation::resolve_equipment_loadout(m_renderer_key);
    std::array<EquipmentHandle, 7> handles{};
    std::size_t sword_slot = m_profile.loadout_slot_count;
    for (std::size_t i = 0; i < m_profile.loadout_slot_count; ++i) {
      handles[i] = loadout_handle_for_slot(loadout, m_profile.loadout_slots[i]);
      if (m_profile.loadout_slots[i] == SwordsmanLoadoutSlot::Sword) {
        sword_slot = i;
      }
    }
    m_weapons.configure(
        m_renderer_key,
        Render::Creature::ArchetypeRegistry::k_humanoid_base,
        std::span<const EquipmentHandle>(handles.data(), m_profile.loadout_slot_count),
        sword_slot);
    // The bow takes the shield arm.
    for (std::size_t i = 0; i < m_profile.loadout_slot_count; ++i) {
      if (m_profile.loadout_slots[i] == SwordsmanLoadoutSlot::Shield) {
        handles[i] = k_invalid_equipment_handle;
      }
    }
    m_bows.configure(
        std::string(m_renderer_key) + "/bow",
        Render::Creature::ArchetypeRegistry::k_humanoid_base,
        std::span<const EquipmentHandle>(handles.data(), m_profile.loadout_slot_count),
        sword_slot);
  }

  void apply_palette_overrides(const SwordsmanStyleConfig& style,
                               const QVector3D& team_tint,
                               HumanoidVariant& variant) const {
    if (m_profile.apply_skin_override && style.skin_color) {
      variant.palette.skin = Humanoid::saturate_color(*style.skin_color);
    }
    Humanoid::ClothBlend blend;
    blend.team = style.cloth_team_weight.value_or(blend.team);
    blend.style = style.cloth_style_weight.value_or(blend.style);
    Humanoid::apply_uniform_palette(variant.palette, style, team_tint, blend);
  }
};

} // namespace

void register_swordsman_style(std::string_view style_key,
                              const SwordsmanStyleConfig& style) {
  style_registry()[std::string(style_key)] = style;
}

void register_swordsman_styles(std::span<const SwordsmanStyleRegistration> styles) {
  for (const auto& style : styles) {
    register_swordsman_style(style.key, style.style);
  }
}

void register_swordsman_renderer_profile(
    EntityRendererRegistry& registry,
    const SwordsmanRendererProfile& profile,
    std::span<const SwordsmanRendererRegistration> renderers) {
  if (profile.ensure_styles_registered != nullptr) {
    profile.ensure_styles_registered();
  }

  for (const auto& renderer : renderers) {
    auto renderer_instance =
        std::make_shared<SwordsmanRenderer>(profile,
                                            renderer.renderer_key,
                                            renderer.creature_asset_id,
                                            renderer.pose_policy);
    register_humanoid_renderer(
        registry, std::string(renderer.renderer_key), renderer_instance);
  }
}

} // namespace Render::GL
