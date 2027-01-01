#include "world_render_snapshot.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "../formation/unit_layout_state.h"
#include "commander_ride.h"
#include "component.h"
#include "core/entity.h"
#include "rampager.h"
#include "vessel.h"
#include "world.h"

namespace Engine::Core {

namespace {

template <typename ComponentType>
void copy_snapshot_component(const Entity& source, Entity& destination) {
  auto const* component = source.get_component<ComponentType>();
  if (component == nullptr) {
    if (destination.get_component<ComponentType>() != nullptr) {
      destination.remove_component<ComponentType>();
    }
    return;
  }
  static_assert(std::is_copy_constructible_v<ComponentType>);
  static_assert(std::is_copy_assignable_v<ComponentType>);
  if (auto* existing = destination.get_component<ComponentType>()) {
    *existing = *component;
    return;
  }
  destination.add_component<ComponentType>(*component);
}

template <typename ComponentType>
auto copy_revisioned_snapshot_component(const Entity& source,
                                        Entity& destination) -> bool {
  auto const* component = source.get_component<ComponentType>();
  if (component == nullptr) {
    if (destination.get_component<ComponentType>() != nullptr) {
      destination.remove_component<ComponentType>();
    }
    return false;
  }
  if (auto* existing = destination.get_component<ComponentType>()) {
    if (existing->revision == component->revision) {
      return true;
    }
    *existing = *component;
    return false;
  }
  destination.add_component<ComponentType>(*component);
  return false;
}

} // namespace
void copy_authoritative_snapshot_components(const Entity& source, Entity& destination) {
  copy_snapshot_component<TransformComponent>(source, destination);
  copy_snapshot_component<UnitComponent>(source, destination);
  copy_snapshot_component<ModTroopComponent>(source, destination);
  copy_snapshot_component<RenderableComponent>(source, destination);
  copy_snapshot_component<MovementComponent>(source, destination);
  copy_snapshot_component<MovementFactsComponent>(source, destination);
  copy_snapshot_component<BuildingComponent>(source, destination);
  copy_snapshot_component<PendingRemovalComponent>(source, destination);
  copy_snapshot_component<AttackComponent>(source, destination);
  // A dragon's fire is aimed at the ground it marked when it inhaled.
  copy_snapshot_component<SpecialAttackComponent>(source, destination);
  copy_snapshot_component<SiegeTowerComponent>(source, destination);
  copy_snapshot_component<WallWalkerComponent>(source, destination);
  copy_snapshot_component<RaftRiderComponent>(source, destination);
  copy_snapshot_component<WallSegmentComponent>(source, destination);
  copy_snapshot_component<AttackTargetComponent>(source, destination);
  copy_snapshot_component<ForestCoverComponent>(source, destination);
  copy_snapshot_component<WadingComponent>(source, destination);
  copy_snapshot_component<CombatStateComponent>(source, destination);
  copy_snapshot_component<FormationContactComponent>(source, destination);
  copy_snapshot_component<WildlifeComponent>(source, destination);
  copy_snapshot_component<BuilderProductionComponent>(source, destination);
  copy_snapshot_component<ProductionComponent>(source, destination);
  copy_snapshot_component<CaptureComponent>(source, destination);
  copy_snapshot_component<CommanderComponent>(source, destination);
  // The weapon drawn in a commander's hand is the one he has equipped.
  copy_snapshot_component<CommanderEquipmentComponent>(source, destination);
  // Who sits on which animal, and whose the horses in the stables are.
  copy_snapshot_component<CommanderRideComponent>(source, destination);
  copy_snapshot_component<SaddleHorseComponent>(source, destination);
  copy_snapshot_component<VesselComponent>(source, destination);
  copy_snapshot_component<CommanderAuraBuffComponent>(source, destination);
  copy_snapshot_component<RpgCommanderActionComponent>(source, destination);
  // The weapon a commander holds is drawn from his stance. Without it here the
  // renderer fell back to "guarding means the blade is out" and a commander
  // with his bow selected raised a sword every time he blocked.
  copy_snapshot_component<RpgCommanderAimComponent>(source, destination);
  copy_snapshot_component<RpgCommanderTargetComponent>(source, destination);
  copy_snapshot_component<HealerComponent>(source, destination);
  copy_snapshot_component<PatrolComponent>(source, destination);
  copy_snapshot_component<QueuedMovesComponent>(source, destination);
  copy_snapshot_component<GuardModeComponent>(source, destination);
  copy_snapshot_component<HoldModeComponent>(source, destination);
  copy_snapshot_component<FormationModeComponent>(source, destination);
  copy_snapshot_component<UnitLayoutStateComponent>(source, destination);
  copy_snapshot_component<UnitTraversalLayoutStateComponent>(source, destination);
  copy_snapshot_component<SpearBraceComponent>(source, destination);
  copy_snapshot_component<StaminaComponent>(source, destination);
  copy_snapshot_component<MoraleComponent>(source, destination);
  copy_snapshot_component<BurningStatusComponent>(source, destination);
  copy_snapshot_component<PoisonedStatusComponent>(source, destination);
  copy_snapshot_component<ChilledStatusComponent>(source, destination);
  copy_snapshot_component<StaggerComponent>(source, destination);
  copy_snapshot_component<PoiseComponent>(source, destination);
  copy_snapshot_component<CombatLaunchComponent>(source, destination);
  copy_snapshot_component<HitFeedbackComponent>(source, destination);
  copy_snapshot_component<WallConstructionSiteComponent>(source, destination);
  copy_snapshot_component<DismantleSiteComponent>(source, destination);
  copy_snapshot_component<FirePatchComponent>(source, destination);
  copy_snapshot_component<DarkPortalComponent>(source, destination);
  copy_snapshot_component<PortalArrivalComponent>(source, destination);
  copy_snapshot_component<RampagerComponent>(source, destination);
  copy_snapshot_component<StructureFireComponent>(source, destination);
  copy_snapshot_component<ElephantComponent>(source, destination);
  copy_snapshot_component<ElephantStompImpactComponent>(source, destination);
  copy_snapshot_component<CatapultLoadingComponent>(source, destination);
  copy_snapshot_component<GateComponent>(source, destination);
  copy_snapshot_component<ResourceCarryComponent>(source, destination);
  copy_snapshot_component<StockpileComponent>(source, destination);
  copy_snapshot_component<FarmComponent>(source, destination);
}

auto copy_presentation_snapshot_components(const Entity& source,
                                           Entity& destination) -> std::uint64_t {
  std::uint64_t skipped = 0;
  copy_snapshot_component<MotionPresentationComponent>(source, destination);
  copy_snapshot_component<CommanderPresentationSampleComponent>(source, destination);
  copy_snapshot_component<CreaturePresentationComponent>(source, destination);
  skipped += copy_revisioned_snapshot_component<FormationRosterPresentationComponent>(
                 source, destination)
                 ? 1U
                 : 0U;
  skipped += copy_revisioned_snapshot_component<FormationPresentationComponent>(
                 source, destination)
                 ? 1U
                 : 0U;
  skipped += copy_revisioned_snapshot_component<FormationHitPresentationComponent>(
                 source, destination)
                 ? 1U
                 : 0U;
  copy_snapshot_component<SoldierCasualtyAnimationComponent>(source, destination);
  copy_snapshot_component<DeathAnimationComponent>(source, destination);
  copy_snapshot_component<ConstructionPreviewComponent>(source, destination);
  copy_snapshot_component<StructureDamagePresentationComponent>(source, destination);
  copy_snapshot_component<StructureRepairPresentationComponent>(source, destination);
  copy_snapshot_component<RpgContactPresentationComponent>(source, destination);
  copy_snapshot_component<CutMarksPresentationComponent>(source, destination);
  copy_snapshot_component<CommanderSignaturePresentationComponent>(source, destination);
  copy_snapshot_component<ProductionCompletionComponent>(source, destination);
  return skipped;
}

auto copy_render_components(const Entity& source,
                            Entity& destination) -> std::uint64_t {
  copy_authoritative_snapshot_components(source, destination);
  const std::uint64_t skipped =
      copy_presentation_snapshot_components(source, destination);

  auto const* traversal = source.get_component<UnitTraversalLayoutStateComponent>();
  auto const* formation = source.get_component<FormationPresentationComponent>();
  auto* transform = destination.get_component<TransformComponent>();
  bool const formation_handles_squeeze =
      formation != nullptr && formation->soldiers.size() > 1U;
  if (transform != nullptr && traversal != nullptr && traversal->active &&
      !formation_handles_squeeze) {
    transform->scale.x *= std::clamp(traversal->lateral_scale, 0.1F, 1.0F);
  }
  return skipped;
}

namespace {

void render_hash_combine(std::uint64_t& seed, std::uint64_t value) {
  seed ^= value + 0x9e3779b97f4a7c15ULL + (seed << 6U) + (seed >> 2U);
}

void render_hash_float(std::uint64_t& seed, float value) {
  render_hash_combine(seed, std::bit_cast<std::uint32_t>(value));
}

} // namespace

namespace {

template <typename Component, typename Predicate>
void mark_unstable_where(const World& world,
                         std::vector<std::uint8_t>& unstable,
                         Predicate&& is_unstable) {
  for (auto [id, component] : world.view<const Component>()) {
    if (is_unstable(component)) {
      unstable[Handle::index_of(id)] = 1U;
    }
  }
}

template <typename... Components>
void mark_unstable_holders(const World& world, std::vector<std::uint8_t>& unstable) {
  auto const mark = [&unstable](std::span<const EntityID> holders) {
    for (EntityID const id : holders) {
      unstable[Handle::index_of(id)] = 1U;
    }
  };
  (mark(world.entities_with<Components>()), ...);
}

} // namespace

// Which entities must be copied into the snapshot whatever their signature
// says. Asked per entity this was some forty component lookups for each of the
// thousands of buildings in a city, on every publish, and nearly every answer
// was "no such component". The question is asked per component instead: each
// storage that can make its owner unstable is walked once, and most of them
// are empty.
void mark_unstable_render_entities(const World& world,
                                   std::vector<std::uint8_t>& unstable) {
  mark_unstable_where<MovementComponent>(
      world, unstable, [](const MovementComponent& movement) {
        return movement.get_has_target() ||
               std::hypot(movement.get_vx(), movement.get_vz()) > 0.001F;
      });
  // The stops of a queued march are drawn from its legs; a troop holding a queue is
  // copied on every publish so a leg taken or cleared shows at once.
  mark_unstable_where<QueuedMovesComponent>(
      world, unstable, [](const QueuedMovesComponent& queued) {
        return !queued.legs.empty();
      });
  mark_unstable_where<MotionPresentationComponent>(
      world, unstable, [](const MotionPresentationComponent& motion) {
        return motion.has_locomotion();
      });
  mark_unstable_where<UnitTraversalLayoutStateComponent>(
      world, unstable, [](const UnitTraversalLayoutStateComponent& traversal) {
        return traversal.active;
      });
  mark_unstable_where<CreaturePresentationComponent>(
      world, unstable, [](const CreaturePresentationComponent& creature) {
        return creature.combat_active || creature.is_constructing ||
               creature.is_healing || creature.is_dying || creature.is_dead ||
               creature.traversal != Animation::TraversalMove::None ||
               creature.flag_rally_planting || creature.authored_action_running;
      });
  mark_unstable_where<AttackTargetComponent>(
      world, unstable, [](const AttackTargetComponent& target) {
        return target.target_id != 0;
      });
  mark_unstable_where<CombatStateComponent>(
      world, unstable, [](const CombatStateComponent& combat) {
        return combat.animation_state != CombatAnimationState::Idle;
      });
  mark_unstable_where<FormationContactComponent>(
      world, unstable, [](const FormationContactComponent& contact) {
        return contact.in_contact || !contact.fronts.empty();
      });
  mark_unstable_where<SoldierCasualtyAnimationComponent>(
      world, unstable, [](const SoldierCasualtyAnimationComponent& casualties) {
        return !casualties.entries.empty();
      });
  mark_unstable_where<WildlifeComponent>(
      world, unstable, [](const WildlifeComponent& wildlife) {
        return wildlife.dazed_timer > 0.0F || wildlife.flinch_timer > 0.0F ||
               wildlife.bite_timer > 0.0F;
      });
  // A ship at its quay stays there. A boat somebody has taken out does not.
  mark_unstable_where<VesselComponent>(
      world, unstable, [](const VesselComponent& vessel) { return !vessel.moored; });
  mark_unstable_holders<PendingRemovalComponent,
                        DeathAnimationComponent,
                        BuilderProductionComponent,
                        CaptureComponent,
                        CommanderComponent,
                        SaddleHorseComponent,
                        CommanderAuraBuffComponent,
                        RpgCommanderActionComponent,
                        RpgCommanderTargetComponent,
                        HealerComponent,
                        BurningStatusComponent,
                        PoisonedStatusComponent,
                        ChilledStatusComponent,
                        StaggerComponent,
                        HitFeedbackComponent,
                        FormationHitPresentationComponent,
                        ConstructionPreviewComponent,
                        WallConstructionSiteComponent,
                        DismantleSiteComponent,
                        WallWalkerComponent,
                        RaftRiderComponent,
                        DarkPortalComponent,
                        PortalArrivalComponent,
                        StructureDamagePresentationComponent,
                        StructureRepairPresentationComponent,
                        ProductionCompletionComponent,
                        RpgContactPresentationComponent,
                        CutMarksPresentationComponent,
                        RampagerComponent,
                        CommanderSignaturePresentationComponent,
                        FirePatchComponent,
                        StructureFireComponent,
                        ElephantStompImpactComponent,
                        CatapultLoadingComponent>(world, unstable);
}

namespace {

// Renderer ids are short and every renderable entity has one, so they are
// folded eight bytes at a time instead of going through std::hash.
void render_hash_text(std::uint64_t& seed, std::string_view text) {
  render_hash_combine(seed, text.size());
  std::size_t offset = 0;
  for (; offset + sizeof(std::uint64_t) <= text.size();
       offset += sizeof(std::uint64_t)) {
    std::uint64_t chunk = 0;
    std::memcpy(&chunk, text.data() + offset, sizeof(chunk));
    render_hash_combine(seed, chunk);
  }
  if (offset < text.size()) {
    std::uint64_t chunk = 0;
    std::memcpy(&chunk, text.data() + offset, text.size() - offset);
    render_hash_combine(seed, chunk);
  }
}

// One tag per component kind, folded in before its fields, so that holding a
// component always moves the signature and two kinds can never be mistaken for
// one another.
enum class SignaturePart : std::uint64_t {
  Transform = 0x5301,
  Unit,
  Farm,
  Production,
  Wildlife,
  ForestCover,
  Wading,
  Stockpile,
  SiegeTower,
  WallWalker,
  WallSegment,
  Gate,
  Renderable,
  UnitLayout,
  Traversal,
  Morale,
  Creature,
  Formation,
  Roster,
  Building,
  Equipment,
};

template <typename Component, typename Fold>
void fold_signatures(const World& world,
                     std::vector<std::uint64_t>& signatures,
                     SignaturePart part,
                     Fold&& fold) {
  for (auto [id, component] : world.view<const Component>()) {
    std::uint64_t& signature = signatures[Handle::index_of(id)];
    render_hash_combine(signature, static_cast<std::uint64_t>(part));
    fold(signature, component);
  }
}

} // namespace

// The signature of every entity at once, indexed by registry slot. An entity
// whose signature matches the one its snapshot copy was made from is not copied
// again. Like the stability marks above this walks each component storage once
// rather than asking every entity for every component.
void compute_render_signatures(const World& world,
                               std::vector<std::uint64_t>& signatures) {
  std::fill(signatures.begin(), signatures.end(), 0xcbf29ce484222325ULL);

  fold_signatures<TransformComponent>(
      world,
      signatures,
      SignaturePart::Transform,
      [](std::uint64_t& signature, const TransformComponent& transform) {
        render_hash_float(signature, transform.position.x);
        render_hash_float(signature, transform.position.y);
        render_hash_float(signature, transform.position.z);
        render_hash_float(signature, transform.building_elevation);
        render_hash_float(signature, transform.rotation.x);
        render_hash_float(signature, transform.rotation.y);
        render_hash_float(signature, transform.rotation.z);
        render_hash_float(signature, transform.scale.x);
        render_hash_float(signature, transform.scale.y);
        render_hash_float(signature, transform.scale.z);
      });
  fold_signatures<UnitComponent>(
      world,
      signatures,
      SignaturePart::Unit,
      [](std::uint64_t& signature, const UnitComponent& unit) {
        render_hash_combine(signature, static_cast<std::uint64_t>(unit.health));
        render_hash_combine(signature, static_cast<std::uint64_t>(unit.max_health));
        render_hash_combine(signature, unit.rank);
        render_hash_combine(signature, static_cast<std::uint64_t>(unit.combat_xp));
        render_hash_combine(signature, unit.building_upgraded ? 1U : 0U);
        render_hash_float(signature, unit.speed);
        render_hash_combine(signature, static_cast<std::uint64_t>(unit.spawn_type));
        render_hash_combine(signature, static_cast<std::uint64_t>(unit.owner_id));
        render_hash_combine(signature, static_cast<std::uint64_t>(unit.nation_id));
        render_hash_combine(
            signature,
            static_cast<std::uint64_t>(unit.render_individuals_per_unit_override));
        render_hash_combine(signature, static_cast<std::uint64_t>(unit.squad_strength));
      });
  fold_signatures<FarmComponent>(
      world,
      signatures,
      SignaturePart::Farm,
      [](std::uint64_t& signature, const FarmComponent& farm) {
        render_hash_combine(signature, static_cast<std::uint64_t>(farm.growth_stage()));
      });
  // Every home in a city carries a ProductionComponent that almost never
  // changes, so it is hashed in full here instead of marking its owner
  // unstable: a building that is hiring changes time_remaining every tick and
  // is still copied on every publish.
  fold_signatures<ProductionComponent>(
      world,
      signatures,
      SignaturePart::Production,
      [](std::uint64_t& signature, const ProductionComponent& production) {
        render_hash_combine(signature,
                            (production.in_progress ? 1U : 0U) |
                                (production.rally_set ? 2U : 0U) |
                                (production.rally_default ? 4U : 0U) |
                                (production.reserve_short ? 8U : 0U) |
                                (production.repeat_active ? 16U : 0U) |
                                (production.has_product_nation ? 32U : 0U) |
                                (production.assembly_cached ? 64U : 0U));
        render_hash_float(signature, production.build_time);
        render_hash_float(signature, production.time_remaining);
        render_hash_combine(signature,
                            static_cast<std::uint64_t>(production.produced_count));
        render_hash_combine(signature,
                            static_cast<std::uint64_t>(production.max_units));
        render_hash_combine(signature,
                            static_cast<std::uint64_t>(production.product_type));
        render_hash_float(signature, production.rally_x);
        render_hash_float(signature, production.rally_z);
        render_hash_combine(signature,
                            static_cast<std::uint64_t>(production.villager_cost));
        render_hash_combine(signature,
                            static_cast<std::uint64_t>(production.manpower_available));
        render_hash_combine(signature,
                            static_cast<std::uint64_t>(production.manpower_ceiling));
        render_hash_combine(signature, production.production_queue.size());
        for (auto const queued : production.production_queue) {
          render_hash_combine(signature, static_cast<std::uint64_t>(queued));
        }
        render_hash_combine(signature,
                            static_cast<std::uint64_t>(production.repeat_product));
        render_hash_combine(signature,
                            static_cast<std::uint64_t>(production.product_nation));
        render_hash_float(signature, production.assembly_x);
        render_hash_float(signature, production.assembly_z);
      });
  fold_signatures<WildlifeComponent>(
      world,
      signatures,
      SignaturePart::Wildlife,
      [](std::uint64_t& signature, const WildlifeComponent& wildlife) {
        render_hash_combine(signature,
                            (wildlife.dazed_timer > 0.0F ? 1U : 0U) |
                                (wildlife.flinch_timer > 0.0F ? 2U : 0U) |
                                (wildlife.bite_timer > 0.0F ? 4U : 0U));
      });
  fold_signatures<ForestCoverComponent>(
      world,
      signatures,
      SignaturePart::ForestCover,
      [](std::uint64_t& signature, const ForestCoverComponent& cover) {
        render_hash_combine(signature, cover.concealed ? 1U : 0U);
        render_hash_combine(signature, cover.seen_by);
        render_hash_combine(signature, cover.kin);
      });
  fold_signatures<WadingComponent>(
      world,
      signatures,
      SignaturePart::Wading,
      [](std::uint64_t& signature, const WadingComponent& wading) {
        render_hash_combine(signature, wading.in_water() ? 1U : 2U);
      });
  fold_signatures<StockpileComponent>(
      world,
      signatures,
      SignaturePart::Stockpile,
      [](std::uint64_t& signature, const StockpileComponent& stockpile) {
        render_hash_float(signature, stockpile.wood_fill);
        render_hash_float(signature, stockpile.stone_fill);
        render_hash_float(signature, stockpile.iron_fill);
        render_hash_float(signature, stockpile.food_fill);
        render_hash_float(signature, stockpile.deposit_flash);
      });
  fold_signatures<SiegeTowerComponent>(
      world,
      signatures,
      SignaturePart::SiegeTower,
      [](std::uint64_t& signature, const SiegeTowerComponent& tower) {
        render_hash_float(signature, tower.ramp);
        render_hash_combine(signature, static_cast<std::uint64_t>(tower.state));
      });
  fold_signatures<WallWalkerComponent>(
      world,
      signatures,
      SignaturePart::WallWalker,
      [](std::uint64_t& signature, const WallWalkerComponent& walker) {
        render_hash_float(signature, walker.elevation);
      });
  fold_signatures<WallSegmentComponent>(
      world,
      signatures,
      SignaturePart::WallSegment,
      [](std::uint64_t& signature, const WallSegmentComponent& wall) {
        const auto& piece = wall.piece;
        render_hash_combine(signature,
                            static_cast<std::uint64_t>(piece.connections) |
                                (piece.walk ? 1ULL << 8U : 0ULL) |
                                (static_cast<std::uint64_t>(piece.stair + 1) << 9U));
        render_hash_float(signature, piece.inward.x);
        render_hash_float(signature, piece.inward.z);
      });
  fold_signatures<GateComponent>(
      world,
      signatures,
      SignaturePart::Gate,
      [](std::uint64_t& signature, const GateComponent& gate) {
        render_hash_float(signature, gate.open_amount);
        render_hash_combine(signature, static_cast<std::uint64_t>(gate.state));
        render_hash_combine(signature, static_cast<std::uint64_t>(gate.manual_mode));
      });
  fold_signatures<RenderableComponent>(
      world,
      signatures,
      SignaturePart::Renderable,
      [](std::uint64_t& signature, const RenderableComponent& renderable) {
        render_hash_text(signature, renderable.renderer_id);
        render_hash_combine(signature,
                            static_cast<std::uint64_t>(renderable.uniform_owner_id));
        render_hash_combine(signature, renderable.visible ? 1U : 0U);
      });
  fold_signatures<CommanderEquipmentComponent>(
      world,
      signatures,
      SignaturePart::Equipment,
      [](std::uint64_t& signature, const CommanderEquipmentComponent& equipment) {
        render_hash_text(signature, equipment.melee.visual);
        render_hash_text(signature, equipment.ranged.visual);
      });
  fold_signatures<UnitLayoutStateComponent>(
      world,
      signatures,
      SignaturePart::UnitLayout,
      [](std::uint64_t& signature, const UnitLayoutStateComponent& layout) {
        render_hash_combine(signature, layout.state);
        render_hash_combine(signature, layout.phase);
        render_hash_combine(signature, layout.layout_id);
        render_hash_float(signature, layout.transition_progress);
      });
  fold_signatures<UnitTraversalLayoutStateComponent>(
      world,
      signatures,
      SignaturePart::Traversal,
      [](std::uint64_t& signature, const UnitTraversalLayoutStateComponent& traversal) {
        render_hash_combine(signature, traversal.portal_id);
        render_hash_combine(signature, static_cast<std::uint64_t>(traversal.mode));
        render_hash_combine(signature,
                            static_cast<std::uint64_t>(traversal.target_mode));
        render_hash_combine(signature, traversal.current_files);
        render_hash_combine(signature, traversal.target_files);
        render_hash_float(signature, traversal.transition_curve);
        render_hash_float(signature, traversal.lateral_scale);
        render_hash_combine(signature, traversal.active ? 1U : 0U);
      });
  fold_signatures<MoraleComponent>(
      world,
      signatures,
      SignaturePart::Morale,
      [](std::uint64_t& signature, const MoraleComponent& morale) {
        render_hash_float(signature, morale.morale);
        render_hash_float(signature, morale.commander_aura_bonus);
        render_hash_combine(signature, morale.wavering ? 1U : 0U);
        render_hash_combine(signature, morale.routing ? 1U : 0U);
      });
  fold_signatures<CreaturePresentationComponent>(
      world,
      signatures,
      SignaturePart::Creature,
      [](std::uint64_t& signature, const CreaturePresentationComponent& creature) {
        render_hash_combine(signature, creature.revision);
      });
  fold_signatures<FormationPresentationComponent>(
      world,
      signatures,
      SignaturePart::Formation,
      [](std::uint64_t& signature, const FormationPresentationComponent& formation) {
        render_hash_combine(signature, formation.revision);
      });
  fold_signatures<FormationRosterPresentationComponent>(
      world,
      signatures,
      SignaturePart::Roster,
      [](std::uint64_t& signature, const FormationRosterPresentationComponent& roster) {
        render_hash_combine(signature, roster.revision);
      });
  for (EntityID const id : world.entities_with<BuildingComponent>()) {
    render_hash_combine(signatures[Handle::index_of(id)],
                        static_cast<std::uint64_t>(SignaturePart::Building));
  }
  for (std::uint64_t& signature : signatures) {
    if (signature == k_render_signature_unstable) {
      signature = 1ULL;
    }
  }
}

} // namespace Engine::Core
