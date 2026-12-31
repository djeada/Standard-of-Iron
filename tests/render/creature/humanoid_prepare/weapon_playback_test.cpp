#include <algorithm>
#include <array>
#include <cstdint>
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "animation/attack_pose_manifest.h"
#include "animation/bpat/bpat_format.h"
#include "animation/clip_manifest.h"
#include "animation/playback_manifest.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/units/commander_catalog.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_catalog.h"
#include "render/cache/static_attachment_spec.h"
#include "render/creature/animation_inputs.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/pipeline/humanoid_playback.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/creature/humanoid/runtime/prepare.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/humanoid_clip_ids.h"
#include "render/creature/pipeline/humanoid_animation_selection.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/pose_intent.h"
#include "render/creature/render_request.h"
#include "render/entity/nations/equipment_loadout_catalog.h"
#include "render/entity/registry.h"
#include "render/equipment/equipment_registry.h"
#include "render/frame/draw_context.h"
#include "render/frame/world_view.h"
#include "tests/render/creature/humanoid_prepare/prepare_test_support.h"

namespace {

using HumanoidTest::CountingSubmitter;
using HumanoidTest::find_archetype_id;
using HumanoidTest::render_bow_mesh_count;
using HumanoidTest::render_runtime_mesh_count;
using HumanoidTest::test_runtime;

auto render_direct_bow_mesh_count(const char* renderer_id,
                                  Game::Units::SpawnType spawn_type,
                                  Game::Systems::NationID nation_id,
                                  bool hold_active) -> int {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  const auto renderer = registry.get(renderer_id);
  EXPECT_TRUE(static_cast<bool>(renderer));
  if (!renderer) {
    return 0;
  }

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  EXPECT_NE(unit, nullptr);
  if (unit == nullptr) {
    return 0;
  }
  unit->spawn_type = spawn_type;
  unit->nation_id = nation_id;
  if (hold_active) {
    auto* hold = entity.add_component<Engine::Core::HoldModeComponent>();
    EXPECT_NE(hold, nullptr);
    if (hold == nullptr) {
      return 0;
    }
    hold->active = true;
    hold->kneel_entry_progress = 1.0F;
  }
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  EXPECT_GT(sink.rigged_calls, 0);
  return sink.meshes;
}

TEST(HumanoidPrepare, BuiltInArchersIdleWithTheBowAtRest) {
  using Render::Creature::AnimationStateId;
  auto& registry = Render::Creature::ArchetypeRegistry::instance();

  for (auto const* key : {"troops/roman/archer", "troops/carthage/archer"}) {
    auto const archetype = find_archetype_id(key);
    ASSERT_NE(archetype, Render::Creature::k_invalid_archetype) << key;
    EXPECT_EQ(registry.bpat_clip(archetype, AnimationStateId::Idle),
              Render::Creature::k_humanoid_idle_bow_rest_clip)
        << key;
    EXPECT_NE(registry.bpat_clip(archetype, AnimationStateId::Idle),
              registry.bpat_clip(archetype, AnimationStateId::AttackBow))
        << key;
  }
}

TEST(HumanoidPrepare, CommanderBowRecoveryStartsAtTheReleasedDrawLength) {
  namespace Actions = Game::Systems::CombatActions;
  using namespace Engine::Core;
  StandaloneEntity scratch(42);
  auto& archer = scratch.entity();
  archer.add_component<UnitComponent>()->spawn_type =
      Game::Units::SpawnType::RomanFieldCommander;
  archer.add_component<CommanderComponent>()->fpv_controlled = true;
  auto* aim = archer.add_component<RpgCommanderAimComponent>();
  auto* action = archer.add_component<RpgCommanderActionComponent>();
  constexpr auto id = Actions::CombatActionId::RpgBowShot;
  auto const* definition = Actions::find_combat_action_definition(id);
  ASSERT_NE(definition, nullptr);
  float const release = Actions::action_event_normalized_time(
      *definition, Actions::CombatActionEventType::ProjectileRelease, 0.0F);
  ASSERT_GT(release, 0.0F);
  action->combat_action_id = static_cast<std::uint8_t>(id);
  action->action_running = true;
  action->normalized_action_time = release + 0.01F;

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.entity = &archer;
  // A tired full draw and a partial draw can have the same power.
  aim->shot_power = RpgCommanderAimComponent::k_exhausted_shot_power;
  auto const recovery = [&](float draw) {
    aim->draw_progress = draw;
    auto const sample = Render::GL::sample_anim_state(ctx);
    EXPECT_TRUE(sample.has_authored_action_phase);
    EXPECT_FLOAT_EQ(Animation::bow_nock_depth(sample.authored_action_phase), 0.0F);
    return sample.authored_action_phase;
  };
  EXPECT_GT(recovery(0.0F), 0.85F);
  EXPECT_NEAR(recovery(0.50F), 0.75F, 0.02F);
  EXPECT_NEAR(recovery(1.0F), Animation::k_bow_anchor_phase, 0.02F);
  action->normalized_action_time = 1.0F;
  EXPECT_FLOAT_EQ(recovery(0.35F), 1.0F);
}

TEST(HumanoidPrepare, CommanderKeepsTheNextArrowNockedWhileStandingAndStepping) {
  using namespace Render::Creature;
  using Pipeline::resolve_humanoid_animation_selection;
  Pipeline::UnitVisualSpec spec{};
  spec.kind = Pipeline::CreatureKind::Humanoid;
  spec.archetype_id = find_archetype_id("troops/roman/archer");
  ASSERT_NE(spec.archetype_id, k_invalid_archetype);
  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.simulation_owns_root_motion = true;
  auto const ready = resolve_humanoid_animation_selection(spec, anim, 1U);
  EXPECT_EQ(ready.state, AnimationStateId::Idle);
  EXPECT_EQ(ready.clip_id, Animation::k_humanoid_attack_bow_clip);
  EXPECT_FLOAT_EQ(ready.phase, 0.0F);

  anim.inputs.time = 3.2F;
  anim.inputs.movement_state = MovementAnimationState::Walk;
  anim.gait.locomotion_presence = 1.0F;
  anim.gait.cycle_phase = 0.37F;
  auto const stepping = resolve_humanoid_animation_selection(spec, anim, 1U);
  EXPECT_EQ(stepping.clip_id, ready.clip_id);
  EXPECT_FLOAT_EQ(stepping.phase, 0.0F);
  EXPECT_EQ(stepping.upper_body_overlay.mode, PlaybackLayerMode::LegsOverlay);
  EXPECT_FLOAT_EQ(stepping.upper_body_overlay.phase, anim.gait.cycle_phase);
  anim.inputs.weapons_slung = true;
  EXPECT_NE(resolve_humanoid_animation_selection(spec, anim, 1U).clip_id,
            ready.clip_id);
}

TEST(HumanoidPrepare, BuiltInArchersUseDedicatedBowHoldClip) {
  using Render::Creature::AnimationStateId;
  auto& registry = Render::Creature::ArchetypeRegistry::instance();

  auto const roman_id = find_archetype_id("troops/roman/archer");
  ASSERT_NE(roman_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(registry.bpat_clip(roman_id, AnimationStateId::Hold),
            Render::Creature::k_humanoid_hold_bow_clip);
  EXPECT_NE(registry.bpat_clip(roman_id, AnimationStateId::Hold),
            registry.bpat_clip(roman_id, AnimationStateId::AttackBow));

  auto const carthage_id = find_archetype_id("troops/carthage/archer");
  ASSERT_NE(carthage_id, Render::Creature::k_invalid_archetype);
  EXPECT_EQ(registry.bpat_clip(carthage_id, AnimationStateId::Hold),
            Render::Creature::k_humanoid_hold_bow_clip);
  EXPECT_NE(registry.bpat_clip(carthage_id, AnimationStateId::Hold),
            registry.bpat_clip(carthage_id, AnimationStateId::AttackBow));
}

TEST(HumanoidPrepare, RoleSpecificClipsSeparateArcherMeleeAndHeldAttacks) {
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;
  spec.animation_manifest.melee_clip_override = Animation::k_humanoid_archer_melee_clip;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  auto melee = resolve_humanoid_animation_selection(spec, anim, 7U);
  ASSERT_TRUE(melee.clip_id.has_value());
  EXPECT_EQ(*melee.clip_id, Animation::k_humanoid_archer_melee_clip);

  spec.animation_manifest.melee_clip_override = Animation::k_unmapped_clip;
  anim.inputs.is_in_hold_mode = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  auto held_spear = resolve_humanoid_animation_selection(spec, anim, 7U);
  ASSERT_TRUE(held_spear.clip_id.has_value());
  EXPECT_EQ(*held_spear.clip_id, Animation::k_humanoid_hold_spear_attack_clip);

  anim.inputs.is_melee = false;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Bow;
  auto held_bow = resolve_humanoid_animation_selection(spec, anim, 7U);
  ASSERT_TRUE(held_bow.clip_id.has_value());
  EXPECT_EQ(*held_bow.clip_id, Animation::k_humanoid_hold_bow_attack_clip);
}

TEST(HumanoidPrepare, ArcherMeleeCyclesBowStrikesInsteadOfFists) {
  using Render::Creature::ArchetypeRegistry;
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;
  using Render::Creature::Pipeline::UnitVisualSpec;

  UnitVisualSpec spec{};
  spec.archetype_id = ArchetypeRegistry::k_humanoid_base;
  spec.animation_manifest.melee_clip_for_variant =
      &Animation::humanoid_archer_melee_clip;

  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;

  std::array<std::uint16_t, 4> const expected{
      Animation::k_humanoid_archer_melee_clip,
      Animation::k_humanoid_archer_melee_sweep_clip,
      Animation::k_humanoid_archer_melee_chop_clip,
      Animation::k_humanoid_archer_melee_clip};
  for (std::uint8_t variant = 0U; variant < expected.size(); ++variant) {
    anim.inputs.attack_variant = variant;
    auto const selection = resolve_humanoid_animation_selection(spec, anim, 7U);
    ASSERT_TRUE(selection.clip_id.has_value()) << int(variant);
    EXPECT_EQ(*selection.clip_id, expected[variant]) << int(variant);
    EXPECT_TRUE(*selection.clip_id < Animation::k_humanoid_unarmed_jab_clip ||
                *selection.clip_id >= Animation::k_humanoid_unarmed_jab_clip +
                                          Animation::k_humanoid_unarmed_variant_count)
        << "archers fight with the bow, not bare fists";
  }
}

TEST(AnimationCorePlaybackManifest, UnarmedStrikesFollowTheAttackTimeline) {
  for (float const attack_phase : {0.10F, 0.48F, 0.90F}) {
    EXPECT_FLOAT_EQ(Animation::resolve_humanoid_playback_phase({
                        .state = Animation::StateId::AttackMelee,
                        .is_attacking = true,
                        .is_melee = true,
                        .attack_phase = attack_phase,
                        .gait_cycle_phase = 0.33F,
                    }),
                    attack_phase)
        << "a builder's punch must land on its own swing, not on the gait cycle";
  }
}

TEST(HumanoidPrepare, BuiltInArchersAndHealersPickTheirOwnMeleeFamily) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const spec_of =
      [&](const char* id) -> const Render::Creature::Pipeline::UnitVisualSpec* {
    auto const* humanoid = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
        registry.get_preparer(registry.get_handle(id)));
    return humanoid != nullptr ? &humanoid->visual_spec() : nullptr;
  };

  for (auto const* id : {"troops/roman/archer",
                         "troops/carthage/archer",
                         "troops/roman/commanders/marcellus"}) {
    auto const* spec = spec_of(id);
    ASSERT_NE(spec, nullptr) << id;
    EXPECT_EQ(spec->animation_manifest.melee_clip_for_variant,
              &Animation::humanoid_archer_melee_clip)
        << id;
  }
  for (auto const* id : {"troops/roman/healer", "troops/carthage/healer"}) {
    auto const* spec = spec_of(id);
    ASSERT_NE(spec, nullptr) << id;
    EXPECT_EQ(spec->animation_manifest.melee_clip_for_variant,
              &Animation::humanoid_unarmed_melee_clip)
        << id;
  }
  EXPECT_EQ(Animation::humanoid_unarmed_melee_clip(0U),
            Animation::k_humanoid_unarmed_jab_clip);
  EXPECT_EQ(Animation::humanoid_unarmed_melee_clip(1U),
            Animation::k_humanoid_unarmed_cross_clip);
  EXPECT_EQ(Animation::humanoid_unarmed_melee_clip(2U),
            Animation::k_humanoid_unarmed_hook_clip);
}

TEST(HumanoidPrepare, ArcherCommanderDrawsSidearmBladeInMeleeAndKeepsBowForRanged) {
  using Render::Creature::Pipeline::resolve_humanoid_animation_selection;

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const* commander = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
      registry.get_preparer(registry.get_handle("troops/roman/commanders/marcellus")));
  ASSERT_NE(commander, nullptr);
  auto const loadout = Render::GL::Nation::resolve_equipment_loadout(
      "troops/roman/commanders/marcellus");
  EXPECT_NE(loadout.bow_handle, Render::GL::k_invalid_equipment_handle);
  EXPECT_NE(loadout.sword_handle, Render::GL::k_invalid_equipment_handle)
      << "Marcellus carries both his bow and a sidearm blade for close quarters";
  ASSERT_NE(commander->secondary_visual_spec(), nullptr);

  Render::GL::DrawContext ctx{};
  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_attacking = true;
  anim.inputs.is_melee = true;
  anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.inputs.has_sword_attack_animation = true;
  anim.inputs.has_authored_action_phase = true;
  anim.inputs.authored_action_phase = 0.4F;
  anim.attack_phase = 0.9F;

  auto const& blade = commander->visual_spec_for_context(ctx, anim.inputs);
  EXPECT_EQ(blade.animation_manifest.melee_clip_for_variant, nullptr);

  std::set<std::uint16_t> strikes;
  for (auto const step : {Animation::SwordAttackAnimation::RpgSlashLeft,
                          Animation::SwordAttackAnimation::RpgSlashRight,
                          Animation::SwordAttackAnimation::RpgThrust}) {
    anim.inputs.sword_attack_animation = step;
    auto const selection = resolve_humanoid_animation_selection(blade, anim, 5U);
    ASSERT_TRUE(selection.clip_id.has_value());
    EXPECT_TRUE(*selection.clip_id == Animation::k_humanoid_rpg_sword_slash_left_clip ||
                *selection.clip_id ==
                    Animation::k_humanoid_rpg_sword_slash_right_clip ||
                *selection.clip_id == Animation::k_humanoid_rpg_sword_thrust_clip)
        << "combo step " << int(step) << " must swing the drawn sidearm sword";
    EXPECT_FLOAT_EQ(selection.phase, 0.4F)
        << "the commander's own action timeline drives the blade strike";
    strikes.insert(*selection.clip_id);
  }
  EXPECT_EQ(strikes.size(), 3U)
      << "slash left, slash right and thrust read as distinct sword strikes";
}

TEST(HumanoidPrepare, AClimbingCommanderSlingsWhatHeHeldAcrossHisBack) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const* commander = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
      registry.get_preparer(registry.get_handle("troops/roman/commanders/marcellus")));
  ASSERT_NE(commander, nullptr);

  using Render::Creature::AttachmentGrip;
  using Render::Humanoid::HumanoidBone;
  auto const count = [](const auto& spec, auto&& wanted) {
    auto const* body =
        Render::Creature::ArchetypeRegistry::instance().get(spec.archetype_id);
    return std::ranges::count_if(body->attachments_view(), wanted);
  };
  auto const held_in_hand = [&](const auto& spec) {
    return count(spec, [](const auto& piece) {
      auto const bone = static_cast<HumanoidBone>(piece.socket_bone_index);
      return bone == HumanoidBone::HandL || bone == HumanoidBone::HandR;
    });
  };
  auto const gripped = [&](const auto& spec) {
    return count(spec,
                 [](const auto& piece) { return piece.grip != AttachmentGrip::None; });
  };

  Render::GL::DrawContext const ctx{};
  Render::GL::AnimationInputs anim{};
  auto const& armed = commander->visual_spec_for_context(ctx, anim);
  ASSERT_GT(held_in_hand(armed), 0);

  anim.weapons_slung = true;
  auto const& climbing = commander->visual_spec_for_context(ctx, anim);
  EXPECT_EQ(held_in_hand(climbing), 0);
  EXPECT_EQ(gripped(climbing), gripped(armed)) << "slung, not dropped";

  EXPECT_EQ(&commander->visual_spec_for_context(ctx, anim), &climbing);

  anim.weapons_slung = false;
  EXPECT_EQ(&commander->visual_spec_for_context(ctx, anim), &armed);
}

TEST(HumanoidPrepare, ABowCommanderKeepsHisBowInHandWhenHeBlocks) {
  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);
  auto const* commander = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
      registry.get_preparer(registry.get_handle("troops/roman/commanders/marcellus")));
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(commander->secondary_visual_spec(), nullptr);

  Engine::Core::World live;
  auto* marcellus = live.create_entity();
  marcellus->add_component<Engine::Core::TransformComponent>();
  marcellus->add_component<Engine::Core::UnitComponent>()->owner_id = 1;
  auto* aim = marcellus->add_component<Engine::Core::RpgCommanderAimComponent>();
  aim->stance = Engine::Core::FpvWeaponStance::Bow;
  aim->stance_resolved = true;

  // The renderer draws from the snapshot, never the live world.
  Engine::Core::World snapshot;
  auto* drawn = snapshot.create_entity();
  (void)Engine::Core::copy_render_components(*marcellus, *drawn);

  Render::GL::DrawContext ctx{};
  ctx.entity = drawn;
  Render::GL::HumanoidAnimationContext anim{};
  anim.inputs.is_guarding = true;
  EXPECT_NE(&commander->visual_spec_for_context(ctx, anim.inputs),
            commander->secondary_visual_spec())
      << "blocking with the bow selected drew the sword";

  aim->stance = Engine::Core::FpvWeaponStance::Melee;
  (void)Engine::Core::copy_render_components(*marcellus, *drawn);
  EXPECT_EQ(&commander->visual_spec_for_context(ctx, anim.inputs),
            commander->secondary_visual_spec())
      << "with the blade selected he blocks with the blade";
}

enum class HeldWeapon : std::uint8_t {
  None,
  Sword,
  Spear,
  Bow
};

auto held_weapon_name(HeldWeapon weapon) -> const char* {
  switch (weapon) {
  case HeldWeapon::Sword:
    return "sword";
  case HeldWeapon::Spear:
    return "spear";
  case HeldWeapon::Bow:
    return "bow";
  case HeldWeapon::None:
    break;
  }
  return "nothing";
}

auto weapon_in_hand_for_context(std::string_view renderer_id,
                                const Render::GL::HumanoidRendererBase& preparer,
                                Engine::Core::Entity& entity) -> HeldWeapon {
  auto const loadout = Render::GL::Nation::resolve_equipment_loadout(renderer_id);
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.entity = &entity;
  auto const anim = Render::GL::sample_anim_state(ctx);
  auto const& active_spec = preparer.visual_spec_for_context(ctx, anim);
  if (preparer.secondary_visual_spec() != nullptr &&
      &active_spec == preparer.secondary_visual_spec()) {
    return loadout.sword_handle != Render::GL::k_invalid_equipment_handle
               ? HeldWeapon::Sword
               : HeldWeapon::None;
  }
  if (loadout.bow_handle != Render::GL::k_invalid_equipment_handle) {
    return HeldWeapon::Bow;
  }
  if (loadout.spear_handle != Render::GL::k_invalid_equipment_handle) {
    return HeldWeapon::Spear;
  }
  if (loadout.sword_handle != Render::GL::k_invalid_equipment_handle) {
    return HeldWeapon::Sword;
  }
  return HeldWeapon::None;
}

auto weapon_a_clip_swings(std::uint16_t clip) -> HeldWeapon {
  switch (clip) {
  case Animation::k_humanoid_attack_sword_a_clip:
  case Animation::k_humanoid_attack_sword_b_clip:
  case Animation::k_humanoid_attack_sword_c_clip:
  case Animation::k_humanoid_rpg_sword_spin_clip:
  case Animation::k_humanoid_rpg_sword_slash_left_clip:
  case Animation::k_humanoid_rpg_sword_slash_right_clip:
  case Animation::k_humanoid_rpg_sword_overhead_clip:
  case Animation::k_humanoid_rpg_sword_thrust_clip:
  case Animation::k_humanoid_rpg_sword_finisher_clip:
    return HeldWeapon::Sword;
  case Animation::k_humanoid_attack_spear_a_clip:
  case Animation::k_humanoid_attack_spear_b_clip:
  case Animation::k_humanoid_attack_spear_c_clip:
  case Animation::k_humanoid_hold_spear_attack_clip:
  case Animation::k_humanoid_rpg_spear_step_clip:
  case Animation::k_humanoid_rpg_spear_thrust_clip:
  case Animation::k_humanoid_rpg_spear_sweep_clip:
  case Animation::k_humanoid_rpg_spear_launcher_clip:
  case Animation::k_humanoid_rpg_spear_finisher_clip:
    return HeldWeapon::Spear;
  case Animation::k_humanoid_rpg_bow_power_clip:
  case Animation::k_humanoid_attack_bow_clip:
  case Animation::k_humanoid_hold_bow_attack_clip:
  case Animation::k_humanoid_archer_melee_clip:
  case Animation::k_humanoid_archer_melee_sweep_clip:
  case Animation::k_humanoid_archer_melee_chop_clip:
    return HeldWeapon::Bow;
  default:
    break;
  }
  return HeldWeapon::None;
}

auto signature_action(Game::Units::CommanderSignatureMove move)
    -> Game::Systems::CombatActions::CombatActionId {
  using Game::Systems::CombatActions::CombatActionId;
  switch (move) {
  case Game::Units::CommanderSignatureMove::BracingThrust:
  case Game::Units::CommanderSignatureMove::PhalanxSweep:
    return CombatActionId::RtsCommanderThrust;
  case Game::Units::CommanderSignatureMove::ConsularRiposte:
  case Game::Units::CommanderSignatureMove::EncirclingCut:
    return CombatActionId::RtsCommanderCut;
  case Game::Units::CommanderSignatureMove::PointBlankVolley:
  case Game::Units::CommanderSignatureMove::HuntingShot:
    return CombatActionId::RtsCommanderShot;
  case Game::Units::CommanderSignatureMove::None:
    break;
  }
  return CombatActionId::None;
}

auto every_action_a_commander_can_pick(
    Game::Systems::CombatActions::WeaponFamily weapon)
    -> std::set<Game::Systems::CombatActions::CombatActionId> {
  using Game::Systems::CombatActions::CombatActionId;
  std::vector<CombatActionId> from{CombatActionId::None};
  for (auto const& definition :
       Game::Systems::CombatActions::all_combat_action_definitions()) {
    from.push_back(definition.id);
  }
  std::set<CombatActionId> picked;
  for (auto const current : from) {
    for (auto const intent : {Engine::Core::CommanderCombatIntentType::Light,
                              Engine::Core::CommanderCombatIntentType::Heavy,
                              Engine::Core::CommanderCombatIntentType::Jump,
                              Engine::Core::CommanderCombatIntentType::Dodge,
                              Engine::Core::CommanderCombatIntentType::Guard,
                              Engine::Core::CommanderCombatIntentType::Special,
                              Engine::Core::CommanderCombatIntentType::WeaponSwitch}) {
      for (bool const airborne : {false, true}) {
        for (bool const beyond_reach : {false, true}) {
          auto const id = Game::Systems::CombatActions::resolve_commander_action(
              current, intent, weapon, airborne, beyond_reach);
          if (id != CombatActionId::None) {
            picked.insert(id);
          }
        }
      }
    }
  }
  return picked;
}

auto clip_a_commander_swings(const Render::GL::HumanoidRendererBase& preparer,
                             Engine::Core::Entity& entity) -> std::uint16_t {
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;
  ctx.animation_time = 10.0F;
  ctx.entity = &entity;

  auto const anim = Render::GL::sample_anim_state(ctx);
  EXPECT_TRUE(anim.is_attacking);
  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      preparer, ctx, anim, test_runtime(0U), prep);
  auto const& requests = prep.bodies.requests();
  if (requests.empty()) {
    ADD_FAILURE() << "the commander produced no body request";
    return Animation::k_unmapped_clip;
  }

  auto const clip_of = [](const auto& layer) {
    return layer.clip_id != Animation::k_unmapped_clip
               ? layer.clip_id
               : Render::Creature::ArchetypeRegistry::instance().resolve_bpat_clip(
                     layer.archetype, layer.state, layer.clip_variant);
  };
  auto const& request = requests.front();
  return request.upper_body_overlay.active() ? clip_of(request.upper_body_overlay)
                                             : clip_of(request);
}

TEST(HumanoidPrepare, EveryCommanderFightsWithTheWeaponHeCarries) {
  using Game::Systems::CombatActions::CombatActionId;

  Render::GL::EntityRendererRegistry registry;
  Render::GL::register_built_in_entity_renderers(registry);

  std::vector<const Game::Units::CommanderDefinition*> roster;
  for (auto const& definition : Game::Units::all_commander_definitions()) {
    roster.push_back(&definition);
  }
  for (auto const& definition : Game::Units::historical_commander_definitions()) {
    roster.push_back(&definition);
  }

  std::set<std::string> commanders_checked;
  for (auto const* listed : roster) {
    auto const& definition = *listed;
    std::string renderer_id = definition.renderer_id;
    if (renderer_id.empty()) {
      auto const* troop_class =
          Game::Units::TroopCatalog::instance().get_class(definition.troop_type);
      ASSERT_NE(troop_class, nullptr);
      renderer_id = troop_class->visuals.renderer_id;
    }
    SCOPED_TRACE(renderer_id);
    auto const loadout = Render::GL::Nation::resolve_equipment_loadout(renderer_id);
    bool const has_any_weapon =
        loadout.sword_handle != Render::GL::k_invalid_equipment_handle ||
        loadout.spear_handle != Render::GL::k_invalid_equipment_handle ||
        loadout.bow_handle != Render::GL::k_invalid_equipment_handle;
    ASSERT_TRUE(has_any_weapon) << "a commander's model carries at least one weapon";
    auto const* preparer = dynamic_cast<const Render::GL::HumanoidRendererBase*>(
        registry.get_preparer(registry.get_handle(renderer_id)));
    ASSERT_NE(preparer, nullptr);

    for (auto const nation :
         {Game::Systems::NationID::RomanRepublic, Game::Systems::NationID::Carthage}) {
      auto const troop =
          Game::Units::historical_commander_troop_for_nation(definition, nation);
      auto const spawn = Game::Units::spawn_typeFromTroopType(troop);
      auto const melee_family = Engine::Core::resolve_combat_attack_family(
          spawn, Engine::Core::AttackComponent::CombatMode::Melee);
      auto const weapon = melee_family == Engine::Core::CombatAttackFamily::Spear
                              ? Game::Systems::CombatActions::WeaponFamily::Spear
                              : Game::Systems::CombatActions::WeaponFamily::Sword;

      auto actions = every_action_a_commander_can_pick(weapon);
      if (auto const* body = Game::Units::commander_definition(troop)) {
        actions.insert(signature_action(body->signature.move));
      }
      actions.erase(CombatActionId::None);
      ASSERT_FALSE(actions.empty());

      for (auto const action_id : actions) {
        for (bool const player_controlled : {true, false}) {
          Engine::Core::StandaloneEntity entity_scratch(77);
          Engine::Core::Entity& entity = entity_scratch.entity();
          auto* unit =
              entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
          auto* commander = entity.add_component<Engine::Core::CommanderComponent>();
          auto* action =
              entity.add_component<Engine::Core::RpgCommanderActionComponent>();
          ASSERT_NE(unit, nullptr);
          ASSERT_NE(commander, nullptr);
          ASSERT_NE(action, nullptr);
          unit->spawn_type = spawn;
          unit->nation_id = nation;
          commander->fpv_controlled = player_controlled;
          action->combat_action_id = static_cast<std::uint8_t>(action_id);
          action->action_running = true;
          action->normalized_action_time = 0.45F;

          HeldWeapon const carried =
              weapon_in_hand_for_context(renderer_id, *preparer, entity);
          ASSERT_NE(carried, HeldWeapon::None);
          std::uint16_t const swing = clip_a_commander_swings(*preparer, entity);
          EXPECT_EQ(weapon_a_clip_swings(swing), carried)
              << (player_controlled ? "player" : "AI") << " action " << int(action_id)
              << " plays clip " << swing << " ("
              << held_weapon_name(weapon_a_clip_swings(swing))
              << ") but the commander holds a " << held_weapon_name(carried);
        }
      }

      for (std::uint8_t variant = 0; variant < 3U; ++variant) {
        Engine::Core::StandaloneEntity entity_scratch(78);
        Engine::Core::Entity& entity = entity_scratch.entity();
        auto* unit =
            entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
        auto* attack = entity.add_component<Engine::Core::AttackComponent>();
        auto* combat_state = entity.add_component<Engine::Core::CombatStateComponent>();
        ASSERT_NE(unit, nullptr);
        ASSERT_NE(attack, nullptr);
        ASSERT_NE(combat_state, nullptr);
        ASSERT_NE(entity.add_component<Engine::Core::CommanderComponent>(), nullptr);
        unit->spawn_type = spawn;
        unit->nation_id = nation;
        attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
        combat_state->animation_state = Engine::Core::CombatAnimationState::Strike;
        combat_state->attack_family = melee_family;
        combat_state->attack_variant = variant;
        combat_state->state_time = 0.15F;
        combat_state->state_duration =
            Engine::Core::CombatStateComponent::k_strike_duration;

        HeldWeapon const carried =
            weapon_in_hand_for_context(renderer_id, *preparer, entity);
        ASSERT_NE(carried, HeldWeapon::None);
        std::uint16_t const swing = clip_a_commander_swings(*preparer, entity);
        EXPECT_EQ(weapon_a_clip_swings(swing), carried)
            << "RTS melee swing " << int(variant) << " plays clip " << swing << " ("
            << held_weapon_name(weapon_a_clip_swings(swing))
            << ") but the commander holds a " << held_weapon_name(carried);
      }
    }
    commanders_checked.insert(renderer_id);
  }
  EXPECT_EQ(commanders_checked.size(), roster.size())
      << "every commander has his own model";
  EXPECT_GE(commanders_checked.size(), 16U);
}

TEST(HumanoidPrepare, BuiltInArchersKeepBowVisibleWhileMoving) {
  EXPECT_GT(render_bow_mesh_count("troops/roman/archer",
                                  Game::Units::SpawnType::Archer,
                                  Game::Systems::NationID::RomanRepublic,
                                  false),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/roman/archer",
                                      Game::Units::SpawnType::Archer,
                                      Game::Systems::NationID::RomanRepublic,
                                      false),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/roman/archer",
                                  Game::Units::SpawnType::Archer,
                                  Game::Systems::NationID::RomanRepublic,
                                  true),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/roman/archer",
                                      Game::Units::SpawnType::Archer,
                                      Game::Systems::NationID::RomanRepublic,
                                      true),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/carthage/archer",
                                  Game::Units::SpawnType::Archer,
                                  Game::Systems::NationID::Carthage,
                                  false),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/carthage/archer",
                                      Game::Units::SpawnType::Archer,
                                      Game::Systems::NationID::Carthage,
                                      false),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/carthage/archer",
                                  Game::Units::SpawnType::Archer,
                                  Game::Systems::NationID::Carthage,
                                  true),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/carthage/archer",
                                      Game::Units::SpawnType::Archer,
                                      Game::Systems::NationID::Carthage,
                                      true),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/roman/horse_archer",
                                  Game::Units::SpawnType::HorseArcher,
                                  Game::Systems::NationID::RomanRepublic,
                                  false),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/roman/horse_archer",
                                      Game::Units::SpawnType::HorseArcher,
                                      Game::Systems::NationID::RomanRepublic,
                                      false),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/roman/horse_archer",
                                  Game::Units::SpawnType::HorseArcher,
                                  Game::Systems::NationID::RomanRepublic,
                                  true),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/roman/horse_archer",
                                      Game::Units::SpawnType::HorseArcher,
                                      Game::Systems::NationID::RomanRepublic,
                                      true),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/carthage/horse_archer",
                                  Game::Units::SpawnType::HorseArcher,
                                  Game::Systems::NationID::Carthage,
                                  false),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/carthage/horse_archer",
                                      Game::Units::SpawnType::HorseArcher,
                                      Game::Systems::NationID::Carthage,
                                      false),
            0);
  EXPECT_GT(render_bow_mesh_count("troops/carthage/horse_archer",
                                  Game::Units::SpawnType::HorseArcher,
                                  Game::Systems::NationID::Carthage,
                                  true),
            0);
  EXPECT_EQ(render_runtime_mesh_count("troops/carthage/horse_archer",
                                      Game::Units::SpawnType::HorseArcher,
                                      Game::Systems::NationID::Carthage,
                                      true),
            0);
}

TEST(HumanoidPrepare, BuiltInFootArchersKeepBowBakedInHold) {
  EXPECT_EQ(render_direct_bow_mesh_count("troops/roman/archer",
                                         Game::Units::SpawnType::Archer,
                                         Game::Systems::NationID::RomanRepublic,
                                         true),
            0);
  EXPECT_EQ(render_direct_bow_mesh_count("troops/carthage/archer",
                                         Game::Units::SpawnType::Archer,
                                         Game::Systems::NationID::Carthage,
                                         true),
            0);
}

TEST(HumanoidPrepare, HumanoidBpatPlaybackFollowsArcherVisibleClipState) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const roman_id = find_archetype_id("troops/roman/archer");
  ASSERT_NE(roman_id, Render::Creature::k_invalid_archetype);

  Render::GL::HumanoidAnimationContext moving_anim{};
  moving_anim.inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  moving_anim.gait.state = Render::GL::HumanoidMotionState::Walk;
  moving_anim.gait.cycle_phase = 0.35F;
  auto const moving = humanoid_bpat_playback_for_anim(
      roman_id, Render::Creature::Bpat::k_species_humanoid, moving_anim);
  ASSERT_TRUE(moving.has_value());
  EXPECT_EQ(moving->clip_id, registry.bpat_clip(roman_id, AnimationStateId::Walk));

  Render::GL::HumanoidAnimationContext hold_anim{};
  hold_anim.inputs.is_in_hold_mode = true;
  hold_anim.inputs.hold_entry_progress = 1.0F;
  hold_anim.gait.state = Render::GL::HumanoidMotionState::Hold;
  hold_anim.gait.cycle_phase = 0.20F;
  auto const hold = humanoid_bpat_playback_for_anim(
      roman_id, Render::Creature::Bpat::k_species_humanoid, hold_anim);
  ASSERT_TRUE(hold.has_value());
  EXPECT_EQ(hold->clip_id, registry.bpat_clip(roman_id, AnimationStateId::Hold));
}

TEST(HumanoidPrepare, LocomotionOverridesStationaryActionFlagsForPlayback) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;

  auto expect_walk = [&](Render::GL::AnimationInputs anim) {
    anim.movement_state = Render::Creature::MovementAnimationState::Walk;
    auto const resolved_pose = Render::Creature::resolve_pose(anim);

    EXPECT_EQ(resolved_pose.intent, Render::Creature::PoseIntent::Walk);
    EXPECT_EQ(resolved_pose.motion_state, Render::GL::HumanoidMotionState::Walk);

    Render::GL::HumanoidAnimationContext anim_ctx{};
    anim_ctx.inputs = anim;
    anim_ctx.gait.state = resolved_pose.motion_state;
    anim_ctx.gait.cycle_phase = 0.35F;

    auto const playback = humanoid_bpat_playback_for_anim(
        archetype_id, Render::Creature::Bpat::k_species_humanoid, anim_ctx);
    ASSERT_TRUE(playback.has_value());
    EXPECT_EQ(playback->clip_id,
              registry.bpat_clip(archetype_id, AnimationStateId::Walk));
  };

  Render::GL::AnimationInputs hold_anim{};
  hold_anim.is_in_hold_mode = true;
  hold_anim.hold_entry_progress = 1.0F;
  expect_walk(hold_anim);

  Render::GL::AnimationInputs exiting_hold_anim{};
  exiting_hold_anim.is_exiting_hold = true;
  exiting_hold_anim.hold_exit_progress = 0.5F;
  expect_walk(exiting_hold_anim);

  Render::GL::AnimationInputs construct_anim{};
  construct_anim.is_constructing = true;
  construct_anim.construction_progress = 0.4F;
  expect_walk(construct_anim);

  Render::GL::AnimationInputs healing_anim{};
  healing_anim.is_healing = true;
  expect_walk(healing_anim);

  Render::GL::AnimationInputs attacking_anim{};
  attacking_anim.is_attacking = true;
  attacking_anim.is_melee = true;
  attacking_anim.attack_family = Engine::Core::CombatAttackFamily::Spear;
  expect_walk(attacking_anim);
}

TEST(HumanoidPrepare, RiderDeathPlaybackUsesMountedDeathClips) {
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  Render::GL::HumanoidAnimationContext dying_anim{};
  dying_anim.inputs.is_dying = true;
  dying_anim.inputs.death_progress = 0.5F;
  auto const dying =
      humanoid_bpat_playback_for_anim(Render::Creature::ArchetypeRegistry::k_rider_base,
                                      Render::Creature::Bpat::k_species_humanoid,
                                      dying_anim);
  ASSERT_TRUE(dying.has_value());
  EXPECT_EQ(dying->clip_id, Render::Creature::k_humanoid_die_mounted_clip);

  Render::GL::HumanoidAnimationContext dead_anim{};
  dead_anim.inputs.is_dead = true;
  dead_anim.inputs.death_progress = 1.0F;
  auto const dead =
      humanoid_bpat_playback_for_anim(Render::Creature::ArchetypeRegistry::k_rider_base,
                                      Render::Creature::Bpat::k_species_humanoid,
                                      dead_anim);
  ASSERT_TRUE(dead.has_value());
  EXPECT_EQ(dead->clip_id, Render::Creature::k_humanoid_dead_mounted_clip);
}

TEST(HumanoidPrepare, SpearAttackPlaybackUsesSpearClipFamily) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const archetype_id = Render::Creature::ArchetypeRegistry::k_humanoid_base;

  Render::GL::HumanoidAnimationContext attack_anim{};
  attack_anim.inputs.is_attacking = true;
  attack_anim.inputs.is_melee = true;
  attack_anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  attack_anim.inputs.attack_variant = 1U;
  attack_anim.gait.state = Render::GL::HumanoidMotionState::Attacking;
  attack_anim.attack_phase = 0.35F;

  auto const attack = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, attack_anim);
  ASSERT_TRUE(attack.has_value());
  EXPECT_EQ(
      attack->clip_id,
      registry.resolve_bpat_clip(archetype_id, AnimationStateId::AttackSpear, 1U));
}

TEST(HumanoidPrepare, LegacySpearPlaybackHelperKeepsHoldBaseClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  Render::GL::EntityRendererRegistry renderer_registry;
  Render::GL::register_built_in_entity_renderers(renderer_registry);
  auto const renderer = renderer_registry.get("troops/roman/spearman");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const archetype_id = find_archetype_id("troops/roman/spearman");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  Render::GL::HumanoidAnimationContext attack_anim{};
  attack_anim.inputs.is_in_hold_mode = true;
  attack_anim.inputs.hold_entry_progress = 1.0F;
  attack_anim.inputs.is_attacking = true;
  attack_anim.inputs.is_melee = true;
  attack_anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Spear;
  attack_anim.inputs.attack_variant = 1U;
  attack_anim.gait.state = Render::GL::HumanoidMotionState::Hold;
  attack_anim.attack_phase = 0.35F;

  auto const attack = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, attack_anim);
  ASSERT_TRUE(attack.has_value());
  EXPECT_EQ(
      attack->clip_id,
      registry.resolve_bpat_clip(archetype_id, AnimationStateId::AttackMelee, 0U));
}

TEST(HumanoidPrepare, LegacyArcherPlaybackHelperKeepsHoldBaseClip) {
  using Render::Creature::AnimationStateId;
  using Render::Creature::Pipeline::humanoid_bpat_playback_for_anim;

  Render::GL::EntityRendererRegistry renderer_registry;
  Render::GL::register_built_in_entity_renderers(renderer_registry);
  auto const renderer = renderer_registry.get("troops/roman/archer");
  ASSERT_TRUE(static_cast<bool>(renderer));

  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;
  ctx.allow_template_cache = false;

  Engine::Core::StandaloneEntity entity_scratch(1);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Archer;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  ctx.entity = &entity;

  CountingSubmitter sink;
  renderer(ctx, sink);
  ASSERT_GT(sink.rigged_calls, 0);

  auto& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const archetype_id = find_archetype_id("troops/roman/archer");
  ASSERT_NE(archetype_id, Render::Creature::k_invalid_archetype);

  Render::GL::HumanoidAnimationContext attack_anim{};
  attack_anim.inputs.is_in_hold_mode = true;
  attack_anim.inputs.hold_entry_progress = 1.0F;
  attack_anim.inputs.is_attacking = true;
  attack_anim.inputs.is_melee = false;
  attack_anim.inputs.attack_family = Engine::Core::CombatAttackFamily::Bow;
  attack_anim.gait.state = Render::GL::HumanoidMotionState::Hold;
  attack_anim.attack_phase = 0.35F;

  auto const attack = humanoid_bpat_playback_for_anim(
      archetype_id, Render::Creature::Bpat::k_species_humanoid, attack_anim);
  ASSERT_TRUE(attack.has_value());
  EXPECT_EQ(
      attack->clip_id,
      registry.resolve_bpat_clip(archetype_id, AnimationStateId::AttackRanged, 0U));
  EXPECT_EQ(attack->clip_id,
            registry.resolve_bpat_clip(archetype_id, AnimationStateId::Hold, 0U));
}

TEST(HumanoidPrepare, AttackRequestsUsePerSoldierVisualPhaseOffsets) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.has_seed_override = true;
  ctx.seed_override = 0x1234ABCDU;

  Engine::Core::StandaloneEntity entity_scratch(42);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->render_individuals_per_unit_override = 15;
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.time = 10.0F;
  anim.is_attacking = true;
  anim.is_melee = true;
  anim.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.attack_variant = 0U;
  anim.finisher_attack = false;
  anim.combat_phase = Render::GL::CombatAnimPhase::WindUp;
  anim.combat_phase_progress = 0.5F;

  Render::Humanoid::HumanoidPreparation prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), prep);

  auto const& requests = prep.bodies.requests();
  ASSERT_GE(requests.size(), 15U);

  std::vector<float> attack_phases;
  std::unordered_set<Render::Creature::AnimationStateId> states;
  for (auto const& request : requests) {
    states.insert(request.state);
    if (request.state == Render::Creature::AnimationStateId::AttackSword) {
      attack_phases.push_back(request.phase);
    }
  }

  EXPECT_EQ(states.size(), 1U);
  EXPECT_EQ(states.count(Render::Creature::AnimationStateId::AttackSword), 1U);
  ASSERT_GE(attack_phases.size(), 2U);
  auto const [min_phase, max_phase] =
      std::minmax_element(attack_phases.begin(), attack_phases.end());
  ASSERT_NE(min_phase, attack_phases.end());
  ASSERT_NE(max_phase, attack_phases.end());
  EXPECT_GT(*max_phase - *min_phase, 0.001F);
}

TEST(HumanoidPrepare, CommanderFpvAttacksKeepAuthoredClipPhaseMapping) {
  Render::GL::HumanoidRendererBase const owner;
  Render::GL::DrawContext ctx{};
  ctx.world_view = Render::WorldView::of(Game::Session::SessionContext::active());
  ctx.force_single_soldier = true;

  Engine::Core::StandaloneEntity entity_scratch(42);
  Engine::Core::Entity& entity = entity_scratch.entity();
  auto* unit = entity.add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(unit, nullptr);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  ctx.entity = &entity;

  Render::GL::AnimationInputs anim{};
  anim.time = 10.0F;
  anim.is_attacking = true;
  anim.is_melee = true;
  anim.attack_family = Engine::Core::CombatAttackFamily::Sword;
  anim.attack_variant = 0U;
  anim.combat_phase = Render::GL::CombatAnimPhase::WindUp;
  anim.combat_phase_progress = 0.5F;

  Render::Humanoid::HumanoidPreparation base_prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), base_prep);
  auto const& base_requests = base_prep.bodies.requests();
  ASSERT_FALSE(base_requests.empty());

  auto* commander = entity.add_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander, nullptr);
  commander->fpv_controlled = true;
  commander->combo_step = 1;
  anim.attack_variant = 1U;
  anim.finisher_attack = true;

  Render::Humanoid::HumanoidPreparation commander_prep;
  Render::Humanoid::prepare_humanoid_instances(
      owner, ctx, anim, test_runtime(0U), commander_prep);
  auto const& commander_requests = commander_prep.bodies.requests();
  ASSERT_FALSE(commander_requests.empty());

  EXPECT_FLOAT_EQ(commander_requests.front().phase, base_requests.front().phase);
}

} // namespace
