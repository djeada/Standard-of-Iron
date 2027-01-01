#pragma once

#include <cstdint>

namespace Engine::Core {

// What a champion is about in the arena. He walks in, salutes, takes the measure of
// his man, goes in for a few blows and gives ground again.
enum class DuelStance : std::uint8_t {
  Entrance,
  Salute,
  Measure,
  Press,
  Recover,
  Triumph
};

// What he does about a blow he sees coming.
enum class DuelAnswer : std::uint8_t {
  None,
  Guard,
  Parry,
  Leap
};

// A champion fighting one man for a crowd. He keeps to the rules of a commander in
// person, guard, parry, leap and posture, and is led by the duellist system alone: no
// order, no ring and no attack of opportunity moves him.
struct DuellistComponent {
  static constexpr std::uint8_t k_no_stroke = 255U;

  DuelStance stance{DuelStance::Entrance};
  // How long he means to keep to it.
  float stance_left{0.0F};
  // Goes up with every stance he takes. It is the seed of his dice and the way round
  // he circles, so the same fight comes out the same.
  std::uint16_t beat{0};
  // Where he stops on his way in to salute.
  float mark_x{0.0F};
  float mark_z{0.0F};
  // The last stroke he saw his man begin, and what he made up his mind to do about it.
  std::uint8_t stroke_seen{k_no_stroke};
  DuelAnswer answer{DuelAnswer::None};
  // The strokes his man has brought at him since he last struck a blow of his own. The
  // longer that goes on the less he stands for it.
  std::uint8_t pressed{0};

  // He has taken his stand: he strikes, and he answers a blow.
  [[nodiscard]] auto on_guard() const noexcept -> bool {
    return stance == DuelStance::Measure || stance == DuelStance::Press ||
           stance == DuelStance::Recover;
  }

  void take(DuelStance next, float seconds) noexcept {
    stance = next;
    stance_left = seconds;
    ++beat;
  }
};

} // namespace Engine::Core
