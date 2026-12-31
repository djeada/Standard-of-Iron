#include "render/entity/blade_trail.h"

#include <algorithm>
#include <cmath>

#include "game/accessibility/motion_settings.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/systems/combat_actions/combat_action_events.h"
#include "game/systems/combat_actions/weapon_trace.h"
#include "game/systems/combat_system/commander_signature_effects.h"

namespace Render::GL {

namespace {

namespace CA = Game::Systems::CombatActions;

// The light hangs from the last stretch of a weapon: most of a sword's blade,
// the head of a spear.
auto lit_from(const QVector3D& base, const QVector3D& tip) -> QVector3D {
  constexpr float k_lit_length = 0.45F;
  QVector3D const along = base - tip;
  return tip + along * (k_lit_length / std::max(k_lit_length, along.length()));
}

auto trail_brightness(const Engine::Core::Entity& fighter,
                      const CA::CombatActionDefinition& blow) -> float {
  constexpr float k_restrained = 0.5F;
  float const brightness = Game::Systems::Combat::commander_strike_intensity(
      blow, fighter.get_component<Engine::Core::CommanderComponent>());
  return Game::Accessibility::MotionSettings::reduced_motion()
             ? brightness * k_restrained
             : brightness;
}

} // namespace

auto blade_trail_of(const Engine::Core::Entity& fighter) -> std::optional<BladeTrail> {
  constexpr float k_seconds = 0.13F;
  constexpr float k_gathering_seconds = 0.045F;
  // It has gone through somebody, and what comes out behind him is slower.
  constexpr float k_after_contact = 0.45F;

  auto const* action =
      fighter.get_component<Engine::Core::RpgCommanderActionComponent>();
  auto const* blow = CA::running_blow(action);
  if (blow == nullptr || !blow->is_commander_blow() ||
      action->action_duration <= 0.0F) {
    return std::nullopt;
  }

  auto const stroke = CA::action_timing(*blow);
  float const met = action->contact_normalized_time;
  float const over = action->turned_aside() ? met : stroke.strike_end;
  float const now = action->action_elapsed_time;
  float const begins = stroke.strike * action->action_duration;
  float const oldest = std::max(begins, now - k_seconds);
  if (now <= oldest || CA::stroke_at(*action, *blow, oldest) >= over) {
    return std::nullopt;
  }

  float const brightness = trail_brightness(fighter, *blow);
  // It gathers with the stroke and dies away behind it, so neither end is an edge.
  auto const light_at = [&](float instant, float phase) {
    float const left = std::clamp(1.0F - ((now - instant) / k_seconds), 0.0F, 1.0F);
    float const gathered =
        std::clamp((instant - begins) / k_gathering_seconds, 0.0F, 1.0F);
    float const spent = met > 0.0F && phase > met ? k_after_contact : 1.0F;
    return phase < over ? left * left * gathered * spent * brightness : 0.0F;
  };

  BladeTrail trail;
  float from = oldest;
  float from_phase = CA::stroke_at(*action, *blow, oldest);
  for (std::size_t i = 0; i < trail.size(); ++i) {
    float const to = std::lerp(
        oldest, now, static_cast<float>(i + 1U) / static_cast<float>(trail.size()));
    float const to_phase = CA::stroke_at(*action, *blow, to);
    auto const cut = CA::sample_authored_weapon_trace_segment(
        fighter,
        *blow,
        {.previous_normalized_time = std::min(from_phase, over),
         .current_normalized_time = std::min(to_phase, over)});
    if (!cut.valid) {
      return std::nullopt;
    }
    trail[i] = {.from_base = lit_from(cut.previous_base, cut.previous_tip),
                .from_tip = cut.previous_tip,
                .to_base = lit_from(cut.current_base, cut.current_tip),
                .to_tip = cut.current_tip,
                .from_light = light_at(from, from_phase),
                .to_light = light_at(to, to_phase)};
    from = to;
    from_phase = to_phase;
  }
  return trail;
}

} // namespace Render::GL
