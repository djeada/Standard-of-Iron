#pragma once

#include <cstdint>
#include <optional>

#include "../../core/component_combat.h"
#include "../../core/duellist.h"
#include "../../util/planar_math.h"

namespace Engine::Core {
class Entity;
}

namespace Game::Systems::CombatActions {
struct CombatActionDefinition;
}

// How a champion fights a duel, as far as it can be told without a world: where he
// wants to stand, how long he waits, and what he does about a blow he sees coming.
namespace Game::Systems::Duel {

struct Span {
  float least{0.0F};
  float most{0.0F};

  [[nodiscard]] constexpr auto at(float roll) const noexcept -> float {
    return least + ((most - least) * roll);
  }
};

// A man's way of fighting comes with the weapon in his hand. Paces are shares of his
// own walking speed, the rest is metres, seconds and shares of the whole.
struct Style {
  // The gap he keeps beyond the reach of his own blow while he looks for his moment.
  float measure{0.0F};
  float circling{0.0F};
  float closing{0.0F};
  float giving_ground{0.0F};
  Span waits;
  Span presses;
  Span recovers;
  // How his attacks open.
  float lunges{0.0F};
  float heavies{0.0F};
  // What becomes of the blows he sees coming. The rest find him.
  float guards{0.0F};
  float parries{0.0F};
  float leaps{0.0F};
  // How often he goes in the moment his man is open.
  float punishes{0.0F};
  // What it takes to shake him, in posture damage.
  float poise{0.0F};
  // How hard he strikes, 1 as in the army view.
  float force{1.0F};
  // How long he gathers himself for an ordinary blow, long enough for it to be read.
  float told{0.50F};
  // One cut that lands is all he wants. He is gone again before the answer comes.
  bool cuts_and_leaps{false};
};

[[nodiscard]] auto style_of(Engine::Core::CombatAttackFamily weapon,
                            bool is_archer) noexcept -> const Style&;
// The same for a champion with the weapon he has in his hand now.
[[nodiscard]] auto style_of(const Engine::Core::Entity& champion) -> const Style&;
// How hard he strikes with it, and 1 for anybody who is no champion.
[[nodiscard]] auto force_of(const Engine::Core::Entity& fighter) -> float;

// What he asks his dice.
enum class Question : std::uint8_t {
  HowLong = 1,
  Opening,
  Lunge,
  Heavy,
  Answer
};

// The same beat of the same man always throws the same.
class Dice {
public:
  constexpr Dice(std::uint32_t man, std::uint32_t beat) noexcept
      : m_seed((man * 2654435761U) ^ (beat * 2246822519U)) {}

  [[nodiscard]] auto roll(Question question) const noexcept -> float;

private:
  std::uint32_t m_seed;
};

// What he sees of the fight this tick.
struct Sight {
  // Toward his man, and how far off he is.
  PlanarPoint way{.x = 0.0F, .z = 1.0F};
  float distance{0.0F};
  // From here his own blow lands.
  float reach{0.0F};
  // His own blow has not run out yet.
  bool striking{false};
  // His man is off his balance, or behind a blow that is spent.
  bool opening{false};
  // His shield has just thrown his man's stroke back. The turn is his.
  bool threw_him_back{false};
  // Away from the walls around him: nothing in the open, 1 long with one at his back.
  PlanarPoint room{};
  // Nothing to climb lies between them.
  bool on_foot{true};
  // His bow carries to where his feet cannot take him: up onto the stands.
  bool shoots_from_here{false};
  // Walls on either hand and his man in the way out: he is shut up in a gate.
  bool hemmed_in{false};
  // What is left of his life, from 1 to 0. A man who bleeds stops biding his time.
  float life{1.0F};
};

// How long a champion holds up his weapon to the man he has come for.
inline constexpr float k_salute_seconds = 2.4F;

// However slow he is about it, by then he has come in.
inline constexpr float k_longest_entrance = 16.0F;

// A man this near has not come to be saluted.
inline constexpr float k_too_near_to_salute = 3.2F;

// After so many strokes running he has had enough. He covers every one that comes and
// goes in over the first that is spent.
inline constexpr int k_fed_up = 2;

// An archer who is caught draws his blade. Once he has got away he takes up the bow.
[[nodiscard]] auto takes_to_the_blade(bool holds_it, float distance) noexcept -> bool;

// The stance he changes to now, if he changes it.
[[nodiscard]] auto
next_stance(const Style& style,
            const Engine::Core::DuellistComponent& duellist,
            const Sight& sight,
            const Dice& dice) noexcept -> std::optional<Engine::Core::DuelStance>;

[[nodiscard]] auto seconds_in(Engine::Core::DuelStance stance,
                              const Style& style,
                              float life,
                              const Dice& dice) noexcept -> float;

// The blow he throws next: what follows from the clean hit he has just had, or how he
// opens on a man who does or does not hold his guard up. Through one who never lets up
// he breaks with a heavy blow, which no light stroke stops.
[[nodiscard]] auto
next_blow(const Style& style,
          const Engine::Core::DuellistComponent& duellist,
          const Sight& sight,
          const CombatActions::CombatActionDefinition* landed,
          bool man_guards,
          const Dice& dice) noexcept -> Engine::Core::CommanderCombatIntentType;

// The step he wants to take, in metres a second, for a man who walks at `pace`.
[[nodiscard]] auto footwork(const Style& style,
                            const Engine::Core::DuellistComponent& duellist,
                            const Sight& sight,
                            float pace) noexcept -> PlanarPoint;

// Out of the way of a blow: back, to the side he circles to, and clear of the wall.
[[nodiscard]] auto leap_direction(const Engine::Core::DuellistComponent& duellist,
                                  const Sight& sight) noexcept -> PlanarPoint;

// What he does about a stroke that is the `pressed`th running.
[[nodiscard]] auto
answer_to_blow(const Style& style,
               bool can_be_guarded,
               int pressed,
               const Dice& dice) noexcept -> Engine::Core::DuelAnswer;

// How fast the clock of his blow runs. He gathers himself before the first blow of an
// attack. What follows from it comes at its own pace.
[[nodiscard]] auto windup_pace(const Style& style,
                               const CombatActions::CombatActionDefinition& blow,
                               float normalized_time,
                               int combo_step) noexcept -> float;

} // namespace Game::Systems::Duel
