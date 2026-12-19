#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <ranges>
#include <string_view>

namespace Game::Commander {

// Values are bit positions in save games. Each discipline has a basic
// technique and an advanced technique that needs it.
enum class Skill {
  Blade = 0,
  Guard = 1,
  Archery = 2,
  Riposte = 3,
  Endurance = 4,
  Precision = 5
};

struct Technique {
  Skill skill;
  std::string_view id;
  Skill prerequisite;
};

inline constexpr std::array<Technique, 6> k_techniques{{
    {Skill::Blade, "blade", Skill::Blade},
    {Skill::Guard, "guard", Skill::Guard},
    {Skill::Archery, "archery", Skill::Archery},
    {Skill::Riposte, "riposte", Skill::Blade},
    {Skill::Endurance, "endurance", Skill::Guard},
    {Skill::Precision, "precision", Skill::Archery},
}};

class Progression {
public:
  [[nodiscard]] auto experience() const -> int { return m_experience; }
  [[nodiscard]] auto learned_mask() const -> int { return m_learned; }

  [[nodiscard]] auto level() const -> int {
    return static_cast<int>(std::ranges::upper_bound(k_thresholds, m_experience) -
                            k_thresholds.begin());
  }

  [[nodiscard]] auto points() const -> int {
    return level() - 1 - std::popcount(static_cast<unsigned>(m_learned));
  }

  [[nodiscard]] auto level_xp() const -> int {
    return m_experience - k_thresholds[static_cast<std::size_t>(level() - 1)];
  }

  [[nodiscard]] auto level_cost() const -> int {
    const auto index = static_cast<std::size_t>(level());
    return index == k_thresholds.size() ? 0
                                        : k_thresholds[index] - k_thresholds[index - 1];
  }

  void earn(int xp) {
    m_experience += std::clamp(xp, 0, k_thresholds.back() - m_experience);
  }

  [[nodiscard]] auto knows(Skill skill) const -> bool {
    return (m_learned & bit(skill)) != 0;
  }

  [[nodiscard]] auto unlocked(const Technique& technique) const -> bool {
    return technique.prerequisite == technique.skill || knows(technique.prerequisite);
  }

  [[nodiscard]] auto can_learn(const Technique& technique) const -> bool {
    return !knows(technique.skill) && unlocked(technique) && points() > 0;
  }

  auto learn(std::string_view id) -> bool {
    const auto it = std::ranges::find(k_techniques, id, &Technique::id);
    if (it == k_techniques.end() || !can_learn(*it)) {
      return false;
    }
    m_learned |= bit(it->skill);
    return true;
  }

  // Rebuild in prerequisite order. A malformed save cannot grant unearned
  // points, a technique without its parent, or a bit this build doesn't know.
  void restore(int xp, int learned) {
    m_experience = std::clamp(xp, 0, k_thresholds.back());
    m_learned = 0;
    for (const auto& technique : k_techniques) {
      if (learned > 0 && (learned & bit(technique.skill)) != 0) {
        learn(technique.id);
      }
    }
  }

  // Weapon comparisons and the combat resolver use the same bonuses.
  [[nodiscard]] auto melee_multiplier() const -> float {
    return knows(Skill::Blade) ? 1.1F : 1.0F;
  }

  [[nodiscard]] auto archery_multiplier() const -> float {
    return knows(Skill::Archery) ? 1.1F : 1.0F;
  }

  [[nodiscard]] auto bow_spread(float degrees) const -> float {
    return knows(Skill::Precision) ? degrees * 0.65F : degrees;
  }

private:
  static constexpr std::array<int, k_techniques.size() + 1> k_thresholds{
      0, 40, 100, 180, 280, 400, 540};

  static constexpr auto bit(Skill skill) -> int { return 1 << static_cast<int>(skill); }

  int m_experience = 0;
  int m_learned = 0;
};

} // namespace Game::Commander
