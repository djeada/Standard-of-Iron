#include "render/entity/saddle_horse_renderer.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

#include "animation/individuality_manifest.h"
#include "game/core/commander_flight.h"
#include "game/core/commander_ride.h"
#include "game/core/component.h"
#include "game/core/death_sequence.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/util/planar_math.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/horse/horse_anatomy_bake.h"
#include "render/creature/horse/horse_components.h"
#include "render/creature/horse/horse_motion.h"
#include "render/creature/horse/prepare.h"
#include "render/creature/pipeline/creature_render_graph.h"
#include "render/creature/pipeline/prepared_submit.h"
#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/quadruped/mount_scale.h"
#include "render/entity/mounted_horse_equipment.h"
#include "render/entity/mounted_swordsman_renderer_base.h"
#include "render/entity/nation_horse_coat.h"
#include "render/entity/registry.h"
#include "render/equipment/horse_equipment_archetype.h"
#include "render/frame/draw_context.h"
#include "render/frame/nation_materials.h"
#include "render/frame/submitter.h"
#include "render/math/creature_math_utils.h"

namespace Render::GL {
namespace {

namespace RCP = Render::Creature::Pipeline;
using Engine::Core::CommanderRideComponent;
using Engine::Core::SaddleHorseComponent;

constexpr float k_moves = 0.10F;

// What a nation puts on its horses.
struct Tack {
  RCP::UnitVisualSpec spec;
  QVector3D leather;
  QVector3D cloth;
};

auto make_tack(std::string_view cavalry,
               const Nation::MaterialPalette& materials) -> Tack {
  auto const config = make_mounted_swordsman_config_from_loadout(cavalry);
  RCP::UnitVisualSpec spec;
  spec.kind = RCP::CreatureKind::Horse;
  spec.debug_name = "troops/saddle_horse";
  // By the name of that cavalry's own mount it is the same body, baked only once.
  spec.archetype_id = resolve_horse_equipment_archetype(
      config.mount_debug_name,
      Render::Creature::ArchetypeRegistry::k_horse_base,
      resolve_mounted_horse_handles(config).as_array());
  return {.spec = spec, .leather = materials.leather, .cloth = materials.cloth};
}

auto tack_of(Game::Systems::NationID nation) -> const Tack& {
  static const Tack k_roman =
      make_tack("troops/roman/horse_swordsman", Nation::k_roman_materials);
  static const Tack k_punic =
      make_tack("troops/carthage/horse_swordsman", Nation::k_carthage_materials);
  return nation == Game::Systems::NationID::Carthage ? k_punic : k_roman;
}

// Pace is measured over the ground and negative when backing up.
struct Going {
  float pace{0.0F};
  bool leaps{false};
  float climb{0.0F};
  float clearance{0.0F};
};

auto going_of(const Engine::Core::Registry& registry,
              const Engine::Core::Mount& horse) -> Going {
  constexpr float k_off_the_ground = 0.03F;
  constexpr float k_drops = -1.0F;
  auto const rider = Engine::Core::rider_of(registry, horse.id);
  auto const* ride = registry.try_get<CommanderRideComponent>(rider);
  auto const* man = registry.try_get<Engine::Core::CommanderComponent>(rider);
  if (man == nullptr || ride->stage != CommanderRideComponent::Stage::Riding) {
    auto const& loose = *registry.try_get<SaddleHorseComponent>(horse.id);
    return {.pace = loose.pace,
            .leaps = loose.air_clearance > k_off_the_ground,
            .climb = k_drops,
            .clearance = loose.air_clearance};
  }
  // A collision can carry the horse sideways along a wall. Only the direction
  // of the stride depends on which way it faces.
  QVector3D const velocity{man->fpv_motion_vx, 0.0F, man->fpv_motion_vz};
  bool const backing = QVector3D::dotProduct(velocity, horse.ahead()) < -k_moves;
  return {.pace = backing ? -velocity.length() : velocity.length(),
          .leaps = man->jump_active,
          .climb = man->airborne_velocity,
          .clearance = man->air_clearance};
}

void lay_down(const Engine::Core::DeathAnimationComponent& death,
              AnimationInputs& inputs) {
  inputs.is_dying = death.state == Engine::Core::DeathSequenceState::Dying;
  inputs.is_dead = !inputs.is_dying;
  inputs.death_progress =
      inputs.is_dead
          ? 1.0F
          : std::clamp(
                death.state_time / std::max(death.state_duration, 0.001F), 0.0F, 1.0F);
  inputs.death_sink_progress =
      inputs.is_dead ? Engine::Core::death_sink_progress(death) : 0.0F;
}

// Nose up as it leaps and down as it lands, about the middle of its barrel.
void tilt_in_the_air(QMatrix4x4& model, float height, float climb) {
  constexpr float k_degrees_per_mps = 2.4F;
  constexpr float k_most_degrees = 11.0F;
  constexpr float k_clear_of_the_ground = 0.25F;
  constexpr float k_barrel_height = 1.1F;
  float const clear = std::clamp(height / k_clear_of_the_ground, 0.0F, 1.0F);
  float const tilt =
      std::clamp(-climb * k_degrees_per_mps, -k_most_degrees, k_most_degrees);
  model.translate(0.0F, k_barrel_height, 0.0F);
  model.rotate(tilt * clear * clear * (3.0F - (2.0F * clear)), 1.0F, 0.0F, 0.0F);
  model.translate(0.0F, -k_barrel_height, 0.0F);
}

auto yaw_of(const QMatrix4x4& model) -> float {
  auto const ahead = model.column(2);
  return Game::Systems::yaw_degrees_from_direction(ahead.x(), ahead.z());
}

auto lod_of(const DrawContext& ctx) -> Render::Creature::CreatureLOD {
  return ctx.force_quadruped_lod
             ? ctx.forced_quadruped_lod
             : RCP::quadruped_lod_from_settings(RCP::CreatureKind::Horse,
                                                std::sqrt(ctx.distance_sq));
}

void render_saddle_horse(const DrawContext& ctx, ISubmitter& out) {
  auto const* horse =
      ctx.entity != nullptr && ctx.world != nullptr
          ? ctx.world->try_get<SaddleHorseComponent>(ctx.entity->get_id())
          : nullptr;
  if (horse == nullptr) {
    return;
  }
  auto pose = pose_saddle_horse(ctx);
  Render::Horse::HorsePreparation prep;
  Render::Horse::prepare_horse_render(tack_of(horse->nation).spec,
                                      ctx,
                                      pose.going.inputs,
                                      pose.going,
                                      pose.profile,
                                      &pose.motion,
                                      lod_of(ctx),
                                      prep,
                                      std::nullopt,
                                      &pose.world);
  RCP::submit_preparation(prep, out);
}

} // namespace

auto pose_saddle_horse(const DrawContext& ctx) -> SaddleHorsePose {
  // Its feet are this far from the middle it turns about.
  constexpr float k_turns_about = 0.8F;
  constexpr float k_degrees = 57.2958F;
  auto const id = ctx.entity->get_id();
  auto const nation = ctx.world->try_get<SaddleHorseComponent>(id)->nation;
  auto const& tack = tack_of(nation);
  auto const seed = Render::Creature::stable_entity_seed(id);

  SaddleHorsePose pose;
  pose.profile = Render::Creature::get_or_bake_horse_anatomy(
                     ctx.entity, seed, tack.leather, tack.cloth, 1.0F)
                     .profile;
  apply_nation_horse_coat(nation, seed, pose.profile.variant);

  auto const at = ctx.model.column(3);
  float const height =
      at.y() - ctx.world_view.terrain_or_empty().resolve_surface_world_y(
                   at.x(), at.z(), 0.0F, at.y());
  auto const& registry = ctx.world->registry();
  auto const horse = Engine::Core::mount_at(registry, id);
  auto const going = horse ? going_of(registry, *horse) : Going{};

  auto& state = *Engine::Core::get_or_add_component<
      Render::Creature::HorseAnimationStateComponent>(ctx.entity);
  float const steps_round = state.turn.advance(yaw_of(ctx.model), ctx.animation_time) /
                            k_degrees * k_turns_about;

  auto& inputs = pose.going.inputs;
  inputs.time = ctx.animation_time;
  pose.going.individuality =
      Animation::resolve_soldier_individuality({.soldier_seed = seed});
  auto& gait = pose.going.gait;
  gait.speed = std::max(std::abs(going.pace), steps_round);
  // However slowly it goes, it goes on its feet.
  bool const moves = gait.speed > k_moves;
  gait.state = moves ? HumanoidMotionState::Walk : HumanoidMotionState::Idle;
  inputs.movement_state = moves ? Render::Creature::MovementAnimationState::Walk
                                : Render::Creature::MovementAnimationState::Idle;
  gait.reverse_gait = going.pace < 0.0F;
  gait.is_airborne = going.leaps;
  gait.cycle_phase = Game::Commander::flight_phase(going.climb, going.clearance);
  if (auto const* death =
          ctx.world->try_get<Engine::Core::DeathAnimationComponent>(id)) {
    lay_down(*death, inputs);
  }

  pose.motion = evaluate_horse_motion(
      pose.profile,
      inputs,
      pose.going,
      &state,
      Render::Creature::Quadruped::mount_model_scale(ctx.world, ctx.entity));
  pose.world = Render::Horse::grounded_horse_world(ctx, inputs, pose.motion);
  // Hoof contact is fitted to terrain. Restore the entire elevation, including
  // the steps and floor under a walking horse, before seating the rider.
  pose.world(1, 3) += height;
  if (gait.is_airborne) {
    tilt_in_the_air(pose.world, going.clearance, going.climb);
  }
  return pose;
}

auto saddle_horse_prewarm_targets() -> std::vector<HumanoidPrewarmTarget> {
  std::vector<HumanoidPrewarmTarget> bodies;
  for (auto const nation :
       {Game::Systems::NationID::RomanRepublic, Game::Systems::NationID::Carthage}) {
    auto const& spec = tack_of(nation).spec;
    if (auto const* asset = RCP::CreatureAssetRegistry::instance().resolve(spec)) {
      bodies.push_back({.asset = asset->id, .archetype = spec.archetype_id});
    }
  }
  return bodies;
}

void register_saddle_horse_renderer(EntityRendererRegistry& registry) {
  // Its gear has to be known before the level bakes what it will draw.
  for (auto const nation :
       {Game::Systems::NationID::RomanRepublic, Game::Systems::NationID::Carthage}) {
    (void)tack_of(nation);
  }
  registry.register_renderer("troops/saddle_horse", render_saddle_horse);
}

} // namespace Render::GL
