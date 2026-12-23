#pragma once

#include "../ai_behavior.h"

namespace Game::Systems::AI {

class RetreatBehavior : public AIBehavior {
public:
  void execute(const AISnapshot& snapshot,
               AIContext& context,
               float delta_time,
               std::vector<AICommand>& out_commands) override;

  [[nodiscard]] auto should_execute(const AISnapshot& snapshot,
                                    const AIContext& context) const -> bool override;

  [[nodiscard]] auto get_priority() const -> BehaviorPriority override {
    return BehaviorPriority::Critical;
  }

  // Concurrent so damaged/withdrawing squads can pull back under Critical
  // priority claims without starving DefendBehavior when the base is attacked.
  [[nodiscard]] auto can_run_concurrently() const -> bool override { return true; }

private:
  float m_retreat_timer = 0.0F;
};

} // namespace Game::Systems::AI
