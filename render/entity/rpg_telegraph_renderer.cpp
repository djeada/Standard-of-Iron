#include "render/entity/rpg_telegraph_renderer.h"

#include <QVector3D>

#include <optional>

#include "game/core/component.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "render/frame/frame_submitter.h"

namespace Render::GL {

namespace {

constexpr float k_telegraph_range = 12.0F;
// Where a weapon is when it is drawn back, in the 1.8 m figure's own space.
constexpr float k_raised_weapon_height = 1.75F;
constexpr float k_glint_radius = 0.10F;
constexpr float k_glint_growth = 0.12F;

constexpr QVector3D k_steel_glint{1.0F, 0.90F, 0.62F};
constexpr QVector3D k_unblockable_glint{1.0F, 0.16F, 0.06F};

auto is_unblockable(const Engine::Core::Entity& attacker) -> bool {
  namespace Actions = Game::Systems::CombatActions;
  auto const* action =
      attacker.get_component<Engine::Core::RpgCommanderActionComponent>();
  auto const* definition =
      action != nullptr
          ? Actions::find_combat_action_definition(
                static_cast<Actions::CombatActionId>(action->combat_action_id))
          : nullptr;
  return definition != nullptr && definition->damage.unblockable;
}

// The man whose blow it is: the soldier of the block who is on the commander,
// or the attacker himself when he fights alone.
auto striking_body(Engine::Core::Entity& attacker, Engine::Core::EntityID commander_id)
    -> std::optional<Game::Systems::RpgCombat::SoldierTarget> {
  if (auto const carrier =
          Game::Systems::RpgCombat::resolve_damage_carrier(attacker, commander_id)) {
    return carrier;
  }
  auto const* aim = attacker.get_component<Engine::Core::AttackTargetComponent>();
  return aim != nullptr && aim->target_id == commander_id
             ? Game::Systems::RpgCombat::resolve_soldier_target(
                   attacker,
                   Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot)
             : std::nullopt;
}

} // namespace

void render_rpg_telegraphs(FrameSubmitter* renderer,
                           Engine::Core::World* snapshot,
                           Engine::Core::EntityID commander_id) {
  if (renderer == nullptr || snapshot == nullptr) {
    return;
  }
  auto const* stand = snapshot->try_get<Engine::Core::TransformComponent>(commander_id);
  if (stand == nullptr) {
    return;
  }
  QVector3D const commander(stand->position.x, stand->position.y, stand->position.z);

  for (auto [id, state] : snapshot->view<Engine::Core::CombatStateComponent>()) {
    if (id == commander_id ||
        state.telegraph_cue != Engine::Core::TelegraphCue::Warning) {
      continue;
    }
    auto* attacker = snapshot->get_entity(id);
    auto const body =
        attacker != nullptr ? striking_body(*attacker, commander_id) : std::nullopt;
    if (!body.has_value() || (body->position - commander).lengthSquared() >
                                 k_telegraph_range * k_telegraph_range) {
      continue;
    }
    // A man the player cannot see gives nothing away.
    if (!renderer->submission_visibility()
             .evaluate_sphere(body->position,
                              body->body_radius,
                              SubmissionFogMode::VisibleOnly,
                              FogExtent::Anchor)
             .fog_visible) {
      continue;
    }
    QVector3D const raised(0.0F, k_raised_weapon_height * body->scale, 0.0F);
    renderer->metal_spark(body->position + raised,
                          is_unblockable(*attacker) ? k_unblockable_glint
                                                    : k_steel_glint,
                          k_glint_radius + (k_glint_growth * state.telegraph_intensity),
                          state.telegraph_intensity,
                          0.0F);
  }
}

} // namespace Render::GL
