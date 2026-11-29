#pragma once

#include "../../core/component_combat.h"

namespace Game::Systems::CombatActions {
struct CombatActionDefinition;
}

namespace Game::Systems::RpgCombat {

struct BowDrawTick {
  float allowed_delta{0.0F};

  bool at_full_draw{false};

  bool started_draw{false};

  bool reached_full_draw{false};

  bool started_straining{false};

  bool loosed{false};

  bool relaxed{false};

  float shot_power{0.0F};
};

void clear_bow_draw(Engine::Core::RpgCommanderAimComponent& aim);

// A blow landing on an archer at the draw shakes the string loose: a light
// one costs him about half of what he had drawn, a heavy one all of it. The
// bow stays in his hands -- drawing it within a sword's reach is his risk to
// take, and this is what it costs. A draw is set back twice at most, so a man
// under a whole company's blows still gets his shot away. True when a draw
// was set back.
auto unsettle_bow_draw(Engine::Core::RpgCommanderAimComponent& aim,
                       Engine::Core::RpgCommanderActionComponent& action,
                       bool heavy_blow) -> bool;

[[nodiscard]] auto aim_spread_degrees(const Engine::Core::RpgCommanderAimComponent& aim,
                                      float stamina_ratio) -> float;

[[nodiscard]] auto
update_bow_draw(Engine::Core::RpgCommanderAimComponent& aim,
                const Engine::Core::RpgCommanderActionComponent& action,
                const Game::Systems::CombatActions::CombatActionDefinition& definition,
                float stamina_ratio,
                float delta_time) -> BowDrawTick;

} // namespace Game::Systems::RpgCombat
