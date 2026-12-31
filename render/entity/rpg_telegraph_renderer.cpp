#include "render/entity/rpg_telegraph_renderer.h"

#include <QVector3D>

#include <optional>

#include "game/core/component.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/weapon_trace.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "render/frame/frame_submitter.h"

namespace Render::GL {

namespace {

using Game::Systems::RpgCombat::k_telegraph_range;
constexpr float k_glint_radius = 0.10F;
constexpr float k_glint_growth = 0.12F;

constexpr QVector3D k_steel_glint{1.0F, 0.90F, 0.62F};
constexpr QVector3D k_unblockable_glint{1.0F, 0.16F, 0.06F};

// Near the point of the weapon he draws back. A soldier's blow has no path of its own:
// there it is where a raised weapon would be.
[[nodiscard]] auto
glint_on(const Engine::Core::Entity& attacker,
         const Game::Systems::RpgCombat::SoldierTarget& body) -> QVector3D {
  constexpr float k_along_the_blade = 0.88F;
  // In the 1.8 m figure's own space.
  constexpr float k_raised_weapon_height = 1.75F;
  auto const weapon = Game::Systems::CombatActions::weapon_of_his_blow(attacker);
  return weapon.valid
             ? weapon.current_base +
                   ((weapon.current_tip - weapon.current_base) * k_along_the_blade)
             : body.position +
                   QVector3D(0.0F, k_raised_weapon_height * body.scale, 0.0F);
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
    auto const strike =
        attacker != nullptr
            ? Game::Systems::RpgCombat::incoming_strike(*attacker, commander_id)
            : std::nullopt;
    if (!strike.has_value() || (strike->source.position - commander).lengthSquared() >
                                   k_telegraph_range * k_telegraph_range) {
      continue;
    }
    auto const& body = strike->source;
    // A man the player cannot see gives nothing away.
    if (!renderer->submission_visibility()
             .evaluate_sphere(body.position,
                              body.body_radius,
                              SubmissionFogMode::VisibleOnly,
                              FogExtent::Anchor)
             .fog_visible) {
      continue;
    }
    renderer->metal_spark(glint_on(*attacker, body),
                          strike->unblockable ? k_unblockable_glint : k_steel_glint,
                          k_glint_radius + (k_glint_growth * state.telegraph_intensity),
                          state.telegraph_intensity,
                          0.0F);
  }
}

} // namespace Render::GL
