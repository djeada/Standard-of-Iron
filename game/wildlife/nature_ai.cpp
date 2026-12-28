#include "nature_ai.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "../core/component.h"
#include "../core/entity.h"
#include "../core/world.h"
#include "wildlife_config.h"
#include "wildlife_rng.h"

namespace Game::Wildlife {

namespace {

constexpr float k_two_pi = 6.28318530718F;
constexpr float k_herd_cohesion_radius = 3.6F;
constexpr float k_herd_max_spread = 7.5F;
constexpr float k_pack_cohesion_radius = 5.5F;
constexpr float k_flee_distance_min = 7.0F;
constexpr float k_flee_distance_max = 11.0F;
constexpr float k_alarm_duration = 3.5F;
constexpr float k_prowl_pause_min = 2.0F;
constexpr float k_prowl_pause_max = 5.5F;
constexpr float k_wolf_defend_leash_multiplier = 2.2F;
constexpr float k_livestock_preference = 0.7F;
constexpr float k_pack_slot_arc = 0.95F;
constexpr float k_pack_ring_reach_fraction = 0.82F;
constexpr float k_pack_ring_min = 0.9F;
constexpr float k_pack_ring_reach_margin = 0.92F;
constexpr float k_pack_slot_jitter = 0.35F;
constexpr float k_flee_arc_jitter = 0.55F;
constexpr float k_flee_herd_pull = 0.45F;
constexpr float k_brisk_distance = 3.2F;
constexpr float k_lunge_reach = 0.9F;
constexpr float k_lunge_stop_fraction = 0.45F;

constexpr float k_flee_min_gain = 2.5F;
constexpr std::array<float, 5> k_flee_veers{{0.0F, 1.05F, -1.05F, 1.95F, -1.95F}};
constexpr float k_wolf_avoid_base_strength = 2.5F;
constexpr float k_civilian_standoff = 3.0F;
constexpr float k_sheep_flee_strength_threshold = 0.5F;
// A frightened sheep hardly ever turns on you, and the more of them watch, the
// likelier.
constexpr float k_sheep_temper_per_head = 0.0008F;
constexpr float k_sheep_charge_radius = 16.0F;

auto wolf_avoid_threshold(const SpeciesConfig& config) -> float {
  return k_wolf_avoid_base_strength * (0.6F + (config.aggression * 1.4F));
}

void bolt_away_from(const NatureContext& ctx,
                    NatureActions& actions,
                    float threat_x,
                    float threat_z,
                    float scatter_radius,
                    float herd_pull = 0.0F) {
  auto& wildlife = *ctx.wildlife;

  float away_x = ctx.x - threat_x;
  float away_z = ctx.z - threat_z;
  if (wildlife.stalled) {

    wildlife.stalled = false;
    away_x = wildlife.home_x - ctx.x;
    away_z = wildlife.home_z - ctx.z;
  }
  float const length = std::sqrt((away_x * away_x) + (away_z * away_z));
  float const herd_x = ctx.herd.center_x - ctx.x;
  float const herd_z = ctx.herd.center_z - ctx.z;
  float const herd_gap = std::max(std::hypot(herd_x, herd_z), 1.0F);
  float const straight_x =
      (length > 0.001F ? away_x / length : 1.0F) + (herd_x / herd_gap * herd_pull);
  float const straight_z =
      (length > 0.001F ? away_z / length : 0.0F) + (herd_z / herd_gap * herd_pull);

  float const arc =
      random_range(wildlife.rng_state, -k_flee_arc_jitter, k_flee_arc_jitter);
  float const cos_arc = std::cos(arc);
  float const sin_arc = std::sin(arc);
  float const dir_x = (straight_x * cos_arc) - (straight_z * sin_arc);
  float const dir_z = (straight_x * sin_arc) + (straight_z * cos_arc);
  float const distance =
      random_range(wildlife.rng_state, k_flee_distance_min, k_flee_distance_max);

  float target_x = ctx.x + (dir_x * distance);
  float target_z = ctx.z + (dir_z * distance);

  for (float const veer : k_flee_veers) {
    float const cos_veer = std::cos(veer);
    float const sin_veer = std::sin(veer);
    float const veer_x = (dir_x * cos_veer) - (dir_z * sin_veer);
    float const veer_z = (dir_x * sin_veer) + (dir_z * cos_veer);
    float candidate_x = ctx.x + (veer_x * distance);
    float candidate_z = ctx.z + (veer_z * distance);

    float open_x = candidate_x;
    float open_z = candidate_z;
    if (actions.pick_open_point(wildlife.rng_state,
                                candidate_x,
                                candidate_z,
                                0.0F,
                                scatter_radius,
                                open_x,
                                open_z)) {
      candidate_x = open_x;
      candidate_z = open_z;
    }

    target_x = candidate_x;
    target_z = candidate_z;

    float const gained_x = candidate_x - ctx.x;
    float const gained_z = candidate_z - ctx.z;
    if ((gained_x * gained_x) + (gained_z * gained_z) >
        k_flee_min_gain * k_flee_min_gain) {
      break;
    }
  }

  wildlife.target_x = target_x;
  wildlife.target_z = target_z;
  actions.set_pace(ctx, Pace::Urgent);
  actions.move_to(ctx, target_x, target_z);
}

auto distance_to(const NatureContext& ctx, const PreyRef& prey) -> float {
  float const dx = prey.x - ctx.x;
  float const dz = prey.z - ctx.z;
  return std::sqrt((dx * dx) + (dz * dz));
}

auto bite_reach(const PreyRef& prey) -> float {
  return k_wolf_bite_windup_range + prey.radius;
}

auto overwhelmed(const NatureContext& ctx) -> bool {
  return ctx.threats->strength_within(ctx.x, ctx.z, ctx.config->alert_radius) >=
         wolf_avoid_threshold(*ctx.config);
}

auto guarded(const NatureContext& ctx, const PreyRef& prey) -> bool {
  return ctx.threats->strength_within(prey.x, prey.z, ctx.config->alert_radius) >=
         wolf_avoid_threshold(*ctx.config);
}

auto pack_ring_radius(const PreyRef& prey, int attackers) -> float {
  float const reach = bite_reach(prey);
  float const abreast =
      (static_cast<float>(std::max(attackers, 1)) * k_pack_slot_arc) / k_two_pi;
  return std::clamp(std::max(abreast, reach * k_pack_ring_reach_fraction),
                    k_pack_ring_min,
                    reach * k_pack_ring_reach_margin);
}

auto pack_slot_angle(const NatureContext& ctx, const PackSlot& slot) -> float {
  int const count = std::max(slot.count, 1);
  int const index = std::clamp(slot.index, 0, count - 1);
  float const share = k_two_pi / static_cast<float>(count);
  float const jitter =
      (static_cast<float>((ctx.wildlife->rng_state >> 12U) & 0xFFU) / 255.0F - 0.5F) *
      share * k_pack_slot_jitter;
  return (share * static_cast<float>(index)) + jitter;
}

void close_and_bite(const NatureContext& ctx,
                    NatureActions& actions,
                    const PreyRef& prey) {
  auto& wildlife = *ctx.wildlife;
  if (wildlife.behavior == Behavior::Roam) {

    wildlife.state_timer = 0.0F;
  }
  wildlife.behavior = Behavior::Stalk;
  wildlife.focus_id = prey.id;
  actions.set_pace(ctx, Pace::Urgent);

  bool const in_reach = distance_to(ctx, prey) <= bite_reach(prey);
  if (in_reach && wildlife.bite_timer <= 0.0F && wildlife.state_timer <= 0.0F) {
    actions.halt(ctx);
    actions.face_toward(ctx, prey.x, prey.z);
    (void)actions.bite(ctx, prey);
    return;
  }
  if (wildlife.bite_timer > 0.0F) {

    actions.halt(ctx);
    actions.face_toward(ctx, prey.x, prey.z);
    return;
  }

  if (wildlife.stalled) {

    wildlife.stalled = false;
    wildlife.orbit += k_two_pi * 0.5F;
  }

  PackSlot const slot = actions.claim_pack_slot(ctx, prey);
  if (in_reach) {

    actions.halt(ctx);
    actions.face_toward(ctx, prey.x, prey.z);
    return;
  }
  float approach_x = 0.0F;
  float approach_z = 0.0F;
  float const reach = bite_reach(prey);
  float const gap = distance_to(ctx, prey);
  if (gap <= reach + k_lunge_reach && gap > 0.001F) {

    float const lunge = reach * k_lunge_stop_fraction;
    approach_x = prey.x + ((ctx.x - prey.x) / gap * lunge);
    approach_z = prey.z + ((ctx.z - prey.z) / gap * lunge);
  } else {
    float const approach_angle = pack_slot_angle(ctx, slot) + wildlife.orbit;
    float const spacing = pack_ring_radius(prey, slot.count);
    approach_x = prey.x + (std::cos(approach_angle) * spacing);
    approach_z = prey.z + (std::sin(approach_angle) * spacing);
  }
  auto const* prey_registry = prey.entity->registry();
  if (auto const* movement =
          prey_registry == nullptr
              ? nullptr
              : prey_registry->try_get<Engine::Core::MovementComponent>(prey.id)) {

    constexpr float lead_seconds = 0.5F;
    approach_x += movement->get_vx() * lead_seconds;
    approach_z += movement->get_vz() * lead_seconds;
  }
  wildlife.target_x = approach_x;
  wildlife.target_z = approach_z;
  actions.move_to(ctx, approach_x, approach_z);
}

auto wander_anchor(const NatureContext& ctx, float& anchor_x, float& anchor_z) -> void {
  auto& wildlife = *ctx.wildlife;
  if (wildlife.stalled) {

    wildlife.stalled = false;
    anchor_x = wildlife.home_x;
    anchor_z = wildlife.home_z;
    return;
  }
  anchor_x = ctx.herd.center_x;
  anchor_z = ctx.herd.center_z;
  float const home_dx = anchor_x - wildlife.home_x;
  float const home_dz = anchor_z - wildlife.home_z;
  if ((home_dx * home_dx) + (home_dz * home_dz) >
      wildlife.roam_radius * wildlife.roam_radius) {
    anchor_x = wildlife.home_x;
    anchor_z = wildlife.home_z;
  }
}

class HerdFleeBehavior : public NatureBehavior {
public:
  explicit HerdFleeBehavior(std::string_view name)
      : m_name(name) {}

  [[nodiscard]] auto name() const noexcept -> std::string_view override {
    return m_name;
  }
  [[nodiscard]] auto priority() const noexcept -> NaturePriority override {
    return NaturePriority::Survival;
  }

  auto try_run(const NatureContext& ctx, NatureActions& actions) -> bool override {
    ThreatQuery threat = wounding_attacker(ctx, actions);
    if (!threat.found) {
      threat = ctx.threats->nearest(ctx.x, ctx.z, ctx.config->alert_radius);
      if (threat.found && threat.strength < k_sheep_flee_strength_threshold) {
        threat.found = false;
      }
    }
    if (!threat.found) {
      threat = actions.nearest_pack_hunter(ctx.x, ctx.z, ctx.config->alert_radius);
    }
    if (!threat.found) {
      return false;
    }

    auto& wildlife = *ctx.wildlife;
    if (wildlife.behavior != Behavior::Flee) {
      actions.note(ctx, NatureEvent::Flee);
    }
    wildlife.behavior = Behavior::Flee;
    wildlife.state_timer = k_alarm_duration;
    actions.alert_herd(wildlife.group_id, k_alarm_duration);
    bolt_away_from(ctx, actions, threat.x, threat.z, 2.5F, k_flee_herd_pull);
    return true;
  }

private:
  static auto wounding_attacker(const NatureContext& ctx,
                                NatureActions& actions) -> ThreatQuery {
    auto& wildlife = *ctx.wildlife;
    if (wildlife.hostile_timer <= 0.0F || wildlife.aggressor_id == 0) {
      return {};
    }
    PreyRef const foe = actions.locate(ctx, wildlife.aggressor_id);
    if (!foe.valid()) {
      wildlife.aggressor_id = 0;
      wildlife.hostile_timer = 0.0F;
      return {};
    }

    ThreatQuery out;
    out.found = true;
    out.x = foe.x;
    out.z = foe.z;
    out.distance = distance_to(ctx, foe);
    out.strength = 1.0F;
    return out;
  }

  std::string_view m_name;
};

// Now and then a frightened sheep has had enough: it puts its head down, runs at
// whoever scared it, butts them once and is off again.
class RamBehavior : public NatureBehavior {
public:
  [[nodiscard]] auto name() const noexcept -> std::string_view override {
    return "sheep.ram";
  }
  [[nodiscard]] auto priority() const noexcept -> NaturePriority override {
    return NaturePriority::Survival;
  }

  auto try_run(const NatureContext& ctx, NatureActions& actions) -> bool override {
    PreyRef const foe = enemy_of(ctx, actions);
    if (!foe.valid()) {
      ctx.wildlife->focus_id = 0;
      return false;
    }
    actions.mark_hostile(ctx, foe.id, false);
    close_and_bite(ctx, actions, foe);
    return true;
  }

private:
  static auto enemy_of(const NatureContext& ctx, NatureActions& actions) -> PreyRef {
    auto& wildlife = *ctx.wildlife;
    if (wildlife.behavior == Behavior::Stalk) {
      bool const has_struck = wildlife.state_timer > 0.0F;
      return has_struck ? PreyRef{} : actions.locate(ctx, wildlife.focus_id);
    }
    float const temper = k_sheep_temper_per_head * static_cast<float>(ctx.herd.alive);
    if (wildlife.alarm_timer <= 0.0F || next_random(wildlife.rng_state) >= temper) {
      return {};
    }
    wildlife.state_timer = 0.0F;
    return actions.nearest_quarry(ctx, k_sheep_charge_radius);
  }
};

class HerdCohesionBehavior : public NatureBehavior {
public:
  explicit HerdCohesionBehavior(std::string_view name)
      : m_name(name) {}

  [[nodiscard]] auto name() const noexcept -> std::string_view override {
    return m_name;
  }
  [[nodiscard]] auto priority() const noexcept -> NaturePriority override {
    return NaturePriority::Interest;
  }

  auto try_run(const NatureContext& ctx, NatureActions& actions) -> bool override {
    auto& wildlife = *ctx.wildlife;
    float const to_center_x = ctx.herd.center_x - ctx.x;
    float const to_center_z = ctx.herd.center_z - ctx.z;
    float const spread =
        std::sqrt((to_center_x * to_center_x) + (to_center_z * to_center_z));
    if (wildlife.alarm_timer <= 0.0F && spread <= k_herd_max_spread) {
      return false;
    }

    actions.set_pace(ctx, spread > k_herd_max_spread ? Pace::Brisk : Pace::Calm);
    wildlife.behavior = Behavior::Roam;

    if (ctx.movement != nullptr && ctx.movement->get_has_target() &&
        !wildlife.stalled) {
      float const held_x = wildlife.target_x - ctx.herd.center_x;
      float const held_z = wildlife.target_z - ctx.herd.center_z;
      if ((held_x * held_x) + (held_z * held_z) <=
          k_herd_cohesion_radius * k_herd_cohesion_radius) {
        return true;
      }
    }

    float open_x = ctx.herd.center_x;
    float open_z = ctx.herd.center_z;
    if (!actions.pick_open_point(wildlife.rng_state,
                                 ctx.herd.center_x,
                                 ctx.herd.center_z,
                                 0.0F,
                                 k_herd_cohesion_radius,
                                 open_x,
                                 open_z)) {
      open_x = ctx.herd.center_x;
      open_z = ctx.herd.center_z;
    }
    wildlife.target_x = open_x;
    wildlife.target_z = open_z;
    actions.move_to(ctx, open_x, open_z);
    return true;
  }

private:
  std::string_view m_name;
};

struct Dwell {
  float chance;
  float shortest;
  float longest;
};

// Stops now and then to do one thing on the spot for a while: graze, lie down, howl.
class SettleBehavior : public NatureBehavior {
public:
  SettleBehavior(std::string_view name, Behavior activity, Dwell dwell)
      : m_name(name)
      , m_activity(activity)
      , m_dwell(dwell) {}

  [[nodiscard]] auto name() const noexcept -> std::string_view override {
    return m_name;
  }
  [[nodiscard]] auto priority() const noexcept -> NaturePriority override {
    return NaturePriority::Routine;
  }

  auto try_run(const NatureContext& ctx, NatureActions& actions) -> bool override {
    auto& wildlife = *ctx.wildlife;
    if (is_settled(wildlife.behavior) && wildlife.state_timer > 0.0F) {
      return wildlife.behavior == m_activity;
    }
    if (next_random(wildlife.rng_state) >= m_dwell.chance) {
      return false;
    }

    actions.set_pace(ctx, Pace::Calm);
    wildlife.behavior = m_activity;
    wildlife.state_timer =
        random_range(wildlife.rng_state, m_dwell.shortest, m_dwell.longest);
    actions.halt(ctx);
    return true;
  }

private:
  std::string_view m_name;
  Behavior m_activity;
  Dwell m_dwell;
};

class DriftBehavior : public NatureBehavior {
public:
  DriftBehavior(std::string_view name,
                float min_radius,
                float max_radius,
                float pause_chance = 0.0F)
      : m_name(name)
      , m_min_radius(min_radius)
      , m_max_radius(max_radius)
      , m_pause_chance(pause_chance) {}

  [[nodiscard]] auto name() const noexcept -> std::string_view override {
    return m_name;
  }
  [[nodiscard]] auto priority() const noexcept -> NaturePriority override {
    return NaturePriority::Ambient;
  }

  auto try_run(const NatureContext& ctx, NatureActions& actions) -> bool override {
    auto& wildlife = *ctx.wildlife;
    if (wildlife.behavior != Behavior::Roam) {
      actions.set_pace(ctx, Pace::Calm);
    }
    wildlife.behavior = Behavior::Roam;
    wildlife.focus_id = 0;

    if (still_walking(ctx)) {
      return true;
    }
    if (m_pause_chance > 0.0F && wildlife.state_timer > 0.0F) {
      return true;
    }
    if (m_pause_chance > 0.0F && next_random(wildlife.rng_state) < m_pause_chance) {
      wildlife.state_timer =
          random_range(wildlife.rng_state, k_prowl_pause_min, k_prowl_pause_max);
      actions.halt(ctx);
      return true;
    }

    float anchor_x = 0.0F;
    float anchor_z = 0.0F;
    wander_anchor(ctx, anchor_x, anchor_z);

    float open_x = anchor_x;
    float open_z = anchor_z;
    if (!actions.pick_open_point(wildlife.rng_state,
                                 anchor_x,
                                 anchor_z,
                                 m_min_radius,
                                 m_max_radius,
                                 open_x,
                                 open_z)) {
      return true;
    }
    float const leg = std::hypot(open_x - ctx.x, open_z - ctx.z);
    actions.set_pace(ctx, leg > k_brisk_distance ? Pace::Brisk : Pace::Calm);
    wildlife.target_x = open_x;
    wildlife.target_z = open_z;
    actions.move_to(ctx, open_x, open_z);
    return true;
  }

private:
  static auto still_walking(const NatureContext& ctx) -> bool {
    return !ctx.wildlife->stalled && ctx.movement != nullptr &&
           ctx.movement->get_has_target();
  }

  std::string_view m_name;
  float m_min_radius;
  float m_max_radius;
  float m_pause_chance;
};

class WolfRetreatBehavior : public NatureBehavior {
public:
  [[nodiscard]] auto name() const noexcept -> std::string_view override {
    return "wolf.retreat";
  }
  [[nodiscard]] auto priority() const noexcept -> NaturePriority override {
    return NaturePriority::Survival;
  }

  auto try_run(const NatureContext& ctx, NatureActions& actions) -> bool override {
    if (!overwhelmed(ctx)) {
      return false;
    }
    ThreatQuery const threat =
        ctx.threats->nearest(ctx.x, ctx.z, ctx.config->alert_radius);
    if (!threat.found) {
      return false;
    }

    auto& wildlife = *ctx.wildlife;
    wildlife.behavior = Behavior::Flee;
    wildlife.state_timer = k_alarm_duration;
    bolt_away_from(ctx, actions, threat.x, threat.z, 3.0F);
    return true;
  }
};

class CorneredBehavior : public NatureBehavior {
public:
  [[nodiscard]] auto name() const noexcept -> std::string_view override {
    return "wolf.cornered";
  }
  [[nodiscard]] auto priority() const noexcept -> NaturePriority override {
    return NaturePriority::Survival;
  }

  auto try_run(const NatureContext& ctx, NatureActions& actions) -> bool override {

    constexpr float k_wolf_body_radius = 0.4F;
    PreyRef const toucher = actions.nearest_quarry(ctx, k_wolf_bite_range + 2.0F);
    if (!toucher.valid() ||
        distance_to(ctx, toucher) >= toucher.radius + k_wolf_body_radius) {
      return false;
    }

    auto const* movement =
        ctx.world->try_get<Engine::Core::MovementComponent>(toucher.id);
    bool const walked_in = movement != nullptr &&
                           (movement->get_has_target() ||
                            std::hypot(movement->get_vx(), movement->get_vz()) > 0.1F);
    if (!walked_in) {
      return false;
    }
    auto& wildlife = *ctx.wildlife;
    if (wildlife.behavior != Behavior::Stalk) {
      actions.note(ctx, NatureEvent::Hunt);
    }
    actions.mark_hostile(ctx, toucher.id, true);
    close_and_bite(ctx, actions, toucher);
    return true;
  }
};

class DefendBehavior : public NatureBehavior {
public:
  [[nodiscard]] auto name() const noexcept -> std::string_view override {
    return "wolf.defend";
  }
  [[nodiscard]] auto priority() const noexcept -> NaturePriority override {
    return NaturePriority::Survival;
  }

  auto try_run(const NatureContext& ctx, NatureActions& actions) -> bool override {
    auto& wildlife = *ctx.wildlife;
    if (wildlife.hostile_timer <= 0.0F || wildlife.aggressor_id == 0) {
      return false;
    }
    if (overwhelmed(ctx)) {
      return false;
    }

    PreyRef const foe = actions.locate(ctx, wildlife.aggressor_id);
    if (!foe.valid()) {
      wildlife.aggressor_id = 0;
      wildlife.hostile_timer = 0.0F;
      return false;
    }
    float const leash = ctx.config->roam_radius * k_wolf_defend_leash_multiplier;
    if (distance_to(ctx, foe) > leash) {
      return false;
    }

    if (wildlife.behavior != Behavior::Stalk) {
      actions.note(ctx, NatureEvent::Hunt);
    }
    actions.mark_hostile(ctx, foe.id, true);
    close_and_bite(ctx, actions, foe);
    return true;
  }
};

class StalkPreyBehavior : public NatureBehavior {
public:
  [[nodiscard]] auto name() const noexcept -> std::string_view override {
    return "wolf.stalk";
  }
  [[nodiscard]] auto priority() const noexcept -> NaturePriority override {
    return NaturePriority::Interest;
  }

  auto try_run(const NatureContext& ctx, NatureActions& actions) -> bool override {
    if (ctx.config->aggression <= 0.0F) {
      return false;
    }

    bool const already_committed =
        ctx.wildlife->behavior == Behavior::Stalk && ctx.wildlife->focus_id != 0;
    if (!already_committed) {
      float const home_dx = ctx.x - ctx.wildlife->home_x;
      float const home_dz = ctx.z - ctx.wildlife->home_z;
      float const leash = ctx.config->roam_radius * k_wolf_defend_leash_multiplier;
      if ((home_dx * home_dx) + (home_dz * home_dz) > leash * leash) {
        return false;
      }
    }

    float const detect_radius = ctx.config->roam_radius * k_wolf_detect_multiplier;
    PreyRef const prey = pick_prey(ctx, actions, detect_radius);
    if (!prey.valid()) {
      return false;
    }

    auto& wildlife = *ctx.wildlife;
    if (wildlife.behavior != Behavior::Stalk) {
      actions.note(ctx, NatureEvent::Hunt);
    }
    if (!prey.livestock) {
      actions.mark_hostile(ctx, prey.id, true);
    }
    close_and_bite(ctx, actions, prey);
    return true;
  }

private:
  static auto pick_prey(const NatureContext& ctx,
                        NatureActions& actions,
                        float detect_radius) -> PreyRef {
    PreyRef const livestock = actions.nearest_prey(ctx, detect_radius);
    PreyRef const quarry = actions.nearest_quarry(ctx, detect_radius);
    bool const prefer_livestock =
        livestock.valid() &&
        (!quarry.valid() || (distance_to(ctx, livestock) * k_livestock_preference) <=
                                distance_to(ctx, quarry));

    PreyRef const first = prefer_livestock ? livestock : quarry;
    PreyRef const second = prefer_livestock ? quarry : livestock;
    if (first.valid() && !guarded(ctx, first)) {
      return first;
    }
    if (second.valid() && !guarded(ctx, second)) {
      return second;
    }
    return {};
  }
};

class MenaceBehavior : public NatureBehavior {
public:
  [[nodiscard]] auto name() const noexcept -> std::string_view override {
    return "wolf.menace";
  }
  [[nodiscard]] auto priority() const noexcept -> NaturePriority override {
    return NaturePriority::Routine;
  }

  auto try_run(const NatureContext& ctx, NatureActions& actions) -> bool override {
    if (ctx.config->aggression < 0.5F) {
      return false;
    }
    float const detect_radius = ctx.config->roam_radius * k_wolf_detect_multiplier;
    ThreatQuery const civilian =
        ctx.threats->nearest(ctx.x, ctx.z, detect_radius, true);
    if (!civilian.found || civilian.distance <= k_civilian_standoff) {
      return false;
    }

    auto& wildlife = *ctx.wildlife;
    wildlife.behavior = Behavior::Stalk;
    wildlife.focus_id = 0;
    actions.set_pace(ctx, Pace::Calm);

    float const dx = civilian.x - ctx.x;
    float const dz = civilian.z - ctx.z;
    float const length = std::sqrt((dx * dx) + (dz * dz));
    float const dir_x = length > 0.001F ? dx / length : 1.0F;
    float const dir_z = length > 0.001F ? dz / length : 0.0F;
    float const standoff = std::max(0.0F, civilian.distance - k_civilian_standoff);
    float target_x = ctx.x + (dir_x * standoff);
    float target_z = ctx.z + (dir_z * standoff);

    if (auto const around = actions.bypass_around_obstacle(
            ctx, civilian.x, civilian.z, k_civilian_standoff)) {
      target_x = around->first;
      target_z = around->second;
    }
    wildlife.target_x = target_x;
    wildlife.target_z = target_z;
    actions.move_to(ctx, target_x, target_z);
    return true;
  }
};

} // namespace

void NatureBrain::add(std::unique_ptr<NatureBehavior> behavior) {
  if (behavior == nullptr) {
    return;
  }
  auto const position =
      std::lower_bound(m_behaviors.begin(),
                       m_behaviors.end(),
                       behavior,
                       [](const std::unique_ptr<NatureBehavior>& lhs,
                          const std::unique_ptr<NatureBehavior>& rhs) {
                         return static_cast<std::uint8_t>(lhs->priority()) >=
                                static_cast<std::uint8_t>(rhs->priority());
                       });
  m_behaviors.insert(position, std::move(behavior));
}

auto NatureBrain::tick(const NatureContext& ctx,
                       NatureActions& actions) -> std::string_view {
  if (ctx.wildlife == nullptr || ctx.config == nullptr || ctx.threats == nullptr) {
    return {};
  }
  for (auto& behavior : m_behaviors) {
    if (behavior->try_run(ctx, actions)) {
      return behavior->name();
    }
  }
  return {};
}

namespace {

template <typename... Behaviors>
auto brain_of(std::unique_ptr<Behaviors>... behaviors) -> NatureBrain {
  NatureBrain brain;
  (brain.add(std::move(behaviors)), ...);
  return brain;
}

template <typename T, typename... Args>
auto act(Args&&... args) -> std::unique_ptr<T> {
  return std::make_unique<T>(std::forward<Args>(args)...);
}

} // namespace

// Chances are per thought, and an idle animal thinks about twice a second.
auto brain_for(Species species) -> NatureBrain {
  switch (species) {
  case Species::Sheep:
    return brain_of(
        act<RamBehavior>(),
        act<HerdFleeBehavior>("sheep.flee"),
        act<HerdCohesionBehavior>("sheep.regroup"),
        act<SettleBehavior>("sheep.rest", Behavior::Rest, Dwell{0.05F, 14.0F, 30.0F}),
        act<SettleBehavior>("sheep.graze", Behavior::Graze, Dwell{0.55F, 3.0F, 8.5F}),
        act<DriftBehavior>("sheep.drift", 1.0F, k_herd_cohesion_radius));
  case Species::Wolf:
    return brain_of(
        act<CorneredBehavior>(),
        act<DefendBehavior>(),
        act<WolfRetreatBehavior>(),
        act<StalkPreyBehavior>(),
        act<MenaceBehavior>(),
        act<SettleBehavior>("wolf.rest", Behavior::Rest, Dwell{0.012F, 16.0F, 32.0F}),
        act<SettleBehavior>("wolf.howl", Behavior::Call, Dwell{0.010F, 4.5F, 4.6F}),
        act<DriftBehavior>("wolf.prowl", 1.5F, k_pack_cohesion_radius, 0.55F));
  case Species::Monkey:
    return brain_of(
        act<HerdFleeBehavior>("monkey.flee"),
        act<HerdCohesionBehavior>("monkey.regroup"),
        act<SettleBehavior>("monkey.doze", Behavior::Rest, Dwell{0.02F, 12.0F, 24.0F}),
        act<SettleBehavior>("monkey.display", Behavior::Call, Dwell{0.03F, 1.9F, 3.8F}),
        act<SettleBehavior>(
            "monkey.forage", Behavior::Graze, Dwell{0.30F, 6.0F, 12.0F}),
        act<DriftBehavior>("monkey.scamper", 1.0F, 6.5F, 0.50F));
  case Species::Bird:
    break;
  }
  return {};
}

} // namespace Game::Wildlife
