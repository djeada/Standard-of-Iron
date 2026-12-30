#include "duel_tactics.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "../combat_actions/combat_action_definition.h"
#include "../combat_system/combat_random.h"

namespace Game::Systems::Duel {

namespace {

namespace CA = CombatActions;
using Engine::Core::CombatAttackFamily;
using Engine::Core::DuelAnswer;
using Engine::Core::DuellistComponent;
using Engine::Core::DuelStance;
using Intent = Engine::Core::CommanderCombatIntentType;

// A spear keeps a man off. He takes his time, thrusts and is quick to cover himself.
constexpr Style k_spear{.measure = 1.05F,
                        .circling = 0.42F,
                        .closing = 1.05F,
                        .giving_ground = 0.62F,
                        .waits = {0.8F, 1.7F},
                        .presses = {1.0F, 2.0F},
                        .recovers = {0.5F, 0.9F},
                        .lunges = 0.45F,
                        .heavies = 0.22F,
                        .guards = 0.36F,
                        .parries = 0.05F,
                        .leaps = 0.08F,
                        .punishes = 0.40F,
                        .poise = 58.0F};

// The blade wants to be close. He waits little, stays longer and turns a blow back.
constexpr Style k_sword{.measure = 0.90F,
                        .circling = 0.55F,
                        .closing = 1.20F,
                        .giving_ground = 0.70F,
                        .waits = {0.6F, 1.5F},
                        .presses = {1.3F, 2.4F},
                        .recovers = {0.4F, 0.7F},
                        .lunges = 0.45F,
                        .heavies = 0.24F,
                        .guards = 0.38F,
                        .parries = 0.13F,
                        .leaps = 0.17F,
                        .punishes = 0.65F,
                        .poise = 66.0F};

// An archer has no shield. He keeps his distance and leaps out of reach. Whoever
// follows him then has him before he gets his breath back.
constexpr Style k_bow{.measure = 6.4F,
                      .circling = 0.62F,
                      .closing = 0.90F,
                      .giving_ground = 0.95F,
                      .waits = {0.5F, 1.2F},
                      .presses = {1.0F, 3.2F},
                      .recovers = {0.3F, 0.6F},
                      .leaps = 0.62F,
                      .punishes = 0.55F,
                      .poise = 56.0F};

// Farther out than this beyond his measure he walks up, he does not circle.
constexpr float k_walks_up = 2.2F;
// He goes in from a little outside his measure too: a lunge covers it.
constexpr float k_goes_in = 0.8F;
constexpr float k_close_in_gain = 2.0F;
constexpr float k_strike_from = 0.97F;

// How hard he works his way out when a wall is near.
constexpr float k_breaks_out = 1.10F;

// In and out by this much while he circles, so that he is never quite where he was.
constexpr float k_probe = 0.32F;
constexpr float k_probe_seconds = 1.3F;

// A man this near has not come to be saluted.
constexpr float k_too_near_to_salute = 3.2F;

// By how much each stroke in a row raises his mind to do something about the next, and
// to go in over it.
constexpr float k_urge_per_stroke = 0.35F;
constexpr float k_counters_per_stroke = 0.20F;
// Near his end he waits only this share of the time he took at first.
constexpr float k_least_patience = 0.55F;

[[nodiscard]] auto circles_to(const DuellistComponent& duellist) noexcept -> float {
  return (duellist.beat & 1U) == 0U ? 1.0F : -1.0F;
}

[[nodiscard]] auto across(const Sight& sight, float side) noexcept -> PlanarPoint {
  return PlanarPoint{.x = sight.way.z, .z = -sight.way.x} * side;
}

} // namespace

auto style_of(CombatAttackFamily weapon) noexcept -> const Style& {
  switch (weapon) {
  case CombatAttackFamily::Spear:
    return k_spear;
  case CombatAttackFamily::Bow:
    return k_bow;
  case CombatAttackFamily::Sword:
  case CombatAttackFamily::None:
    break;
  }
  return k_sword;
}

auto Dice::roll(Question question) const noexcept -> float {
  return Combat::deterministic_unit_roll(m_seed, static_cast<std::uint32_t>(question));
}

auto next_stance(const Style& style,
                 const DuellistComponent& duellist,
                 const Sight& sight,
                 const Dice& dice) noexcept -> std::optional<DuelStance> {
  bool const over = duellist.stance_left <= 0.0F;
  bool const met = sight.distance < k_too_near_to_salute;
  auto const goes_in_over_a_spent_blow = [&] {
    float const counters = k_counters_per_stroke * static_cast<float>(duellist.pressed);
    return sight.opening && dice.roll(Question::Opening) < style.punishes + counters;
  };
  switch (duellist.stance) {
  case DuelStance::Entrance:
    return met    ? std::optional(DuelStance::Measure)
           : over ? std::optional(DuelStance::Salute)
                  : std::nullopt;
  case DuelStance::Salute:
    return met || over ? std::optional(DuelStance::Measure) : std::nullopt;
  case DuelStance::Measure: {
    bool const within = sight.distance <= sight.reach + style.measure + k_goes_in;
    return within && (over || goes_in_over_a_spent_blow())
               ? std::optional(DuelStance::Press)
               : std::nullopt;
  }
  case DuelStance::Press:
    return over && !sight.striking ? std::optional(DuelStance::Recover) : std::nullopt;
  case DuelStance::Recover:
    if (duellist.pressed >= k_fed_up && goes_in_over_a_spent_blow()) {
      return DuelStance::Press;
    }
    return over ? std::optional(DuelStance::Measure) : std::nullopt;
  case DuelStance::Triumph:
    break;
  }
  return std::nullopt;
}

auto seconds_in(DuelStance stance,
                const Style& style,
                float life,
                const Dice& dice) noexcept -> float {
  float const roll = dice.roll(Question::HowLong);
  float const patience = std::lerp(k_least_patience, 1.0F, life);
  switch (stance) {
  case DuelStance::Salute:
    return k_salute_seconds;
  case DuelStance::Measure:
    return style.waits.at(roll) * patience;
  case DuelStance::Press:
    return style.presses.at(roll);
  case DuelStance::Recover:
    return style.recovers.at(roll) * patience;
  case DuelStance::Entrance:
  case DuelStance::Triumph:
    break;
  }
  return 0.0F;
}

auto next_blow(const Style& style,
               const Sight& sight,
               const CA::CombatActionDefinition* landed,
               bool man_guards,
               const Dice& dice) noexcept -> Intent {
  bool const heavy = dice.roll(Question::Heavy) < style.heavies;
  if (landed != nullptr) {
    // The way up in the air is for a hero with a crowd round him. Two men who fight
    // for their lives keep their feet on the sand.
    auto const* closing = CA::find_combat_action_definition(landed->next_heavy);
    bool const grounded =
        closing != nullptr && closing->role != CA::CommanderActionRole::Launcher;
    return heavy && grounded ? Intent::Heavy : Intent::Light;
  }
  bool const outside = sight.distance > sight.reach * k_strike_from;
  bool const lunge = outside && dice.roll(Question::Lunge) < style.lunges;
  return lunge || heavy || man_guards ? Intent::Heavy : Intent::Light;
}

auto footwork(const Style& style,
              const DuellistComponent& duellist,
              const Sight& sight,
              float pace) noexcept -> PlanarPoint {
  float const probe = k_probe * std::sin(duellist.stance_left * 2.0F *
                                         std::numbers::pi_v<float> / k_probe_seconds);
  float const keeps = sight.reach + style.measure;
  float const side = circles_to(duellist);
  switch (duellist.stance) {
  case DuelStance::Measure: {
    float const left = sight.distance - keeps - probe;
    if (left > k_walks_up) {
      return sight.way * (pace * style.closing);
    }
    float const in =
        std::clamp(left * k_close_in_gain, -style.giving_ground, 0.6F * style.closing);
    return ((sight.way * in) + (across(sight, side) * style.circling) +
            (sight.room * k_breaks_out)) *
           pace;
  }
  case DuelStance::Press:
    return sight.distance > sight.reach * k_strike_from
               ? sight.way * (pace * style.closing)
               : PlanarPoint{};
  case DuelStance::Recover: {
    float const back = sight.distance < keeps ? style.giving_ground : 0.0F;
    return ((sight.way * -back) + (across(sight, side) * (0.5F * style.circling)) +
            (sight.room * k_breaks_out)) *
           pace;
  }
  case DuelStance::Entrance:
  case DuelStance::Salute:
  case DuelStance::Triumph:
    break;
  }
  return {};
}

auto leap_direction(const DuellistComponent& duellist,
                    const Sight& sight) noexcept -> PlanarPoint {
  constexpr float k_clears_the_wall = 2.5F;
  auto const way = across(sight, circles_to(duellist)) - sight.way +
                   (sight.room * k_clears_the_wall);
  float const length = planar_length(way);
  return length > 0.1F ? way * (1.0F / length) : sight.way * -1.0F;
}

auto answer_to_blow(const Style& style,
                    bool can_be_guarded,
                    int pressed,
                    const Dice& dice) noexcept -> DuelAnswer {
  float const urge = 1.0F + (k_urge_per_stroke * static_cast<float>(pressed));
  float roll = dice.roll(Question::Answer) / urge;
  if (!can_be_guarded) {
    return roll < style.leaps + style.guards ? DuelAnswer::Leap : DuelAnswer::None;
  }
  struct Share {
    DuelAnswer answer;
    float of;
  };
  for (auto const& [answer, of] : {Share{DuelAnswer::Parry, style.parries},
                                   Share{DuelAnswer::Guard, style.guards},
                                   Share{DuelAnswer::Leap, style.leaps}}) {
    if (roll < of) {
      return answer;
    }
    roll -= of;
  }
  return DuelAnswer::None;
}

auto windup_pace(const CA::CombatActionDefinition& blow,
                 float normalized_time,
                 int combo_step) noexcept -> float {
  constexpr float k_told = 0.50F;
  constexpr float k_told_per_weight = 0.57F;
  constexpr float k_told_shot = 0.85F;
  auto const timing = CA::action_timing(blow);
  float const on_its_way =
      blow.requires_projectile_release
          ? CA::action_event_normalized_time(
                blow, CA::CombatActionEventType::ProjectileRelease, timing.active)
          : timing.strike;
  if (combo_step > 0 || normalized_time >= on_its_way) {
    return 1.0F;
  }
  float const told =
      blow.requires_projectile_release
          ? k_told_shot
          : k_told + (k_told_per_weight * (CA::blow_weight(blow) - 1.0F));
  return std::min(1.0F, on_its_way * blow.duration_seconds / told);
}

} // namespace Game::Systems::Duel
