#include "render/entity/street_mood.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <ranges>
#include <utility>

#include "game/core/component_combat.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/rampager.h"
#include "game/core/world.h"
#include "game/units/combat_role.h"

namespace Render::GL {
namespace {

constexpr float k_elbow_room = 1.7F;
constexpr float k_longest_step = 1.0F;
constexpr float k_blade_scare = 4.5F;
constexpr float k_duck_seconds = 0.18F;
constexpr float k_rise_seconds = 0.45F;
constexpr float k_notice_metres = 5.0F;
constexpr float k_raid_near = 24.0F;
constexpr float k_raid_far = 34.0F;
// Metres a second that a cheer travels, and radians a second that a chant does.
constexpr float k_cheer_speed = 42.0F;
constexpr float k_chant_speed = 1.40F;
constexpr float k_triumph_seconds = 12.0F;
constexpr float k_tau = 2.0F * std::numbers::pi_v<float>;

auto smooth(float t) -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - (2.0F * t));
}

auto flat_distance(const QVector3D& a, const QVector3D& b) -> float {
  return std::hypot(a.x() - b.x(), a.z() - b.z());
}

// Up fast as the blade starts, down as the swing dies.
auto swing_of(const Engine::Core::RpgCommanderActionComponent* action) -> float {
  if (action == nullptr || !action->action_running) {
    return 0.0F;
  }
  float const left = action->action_duration - action->action_elapsed_time;
  return smooth(action->action_elapsed_time / k_duck_seconds) *
         smooth(left / k_rise_seconds);
}

auto cheer_of(const Engine::Core::RpgCommanderActionComponent* action) -> float {
  if (action == nullptr || !action->action_running ||
      action->contact_normalized_time <= 0.0F) {
    return 0.0F;
  }
  float const since = action->action_elapsed_time -
                      action->contact_normalized_time * action->action_duration;
  float const left = action->action_duration - action->action_elapsed_time;
  return smooth(since / 0.14F) * smooth(left / 0.22F);
}

// Up from his seat, on his feet for so long and down again.
auto stands_up(float age, float seconds) -> float {
  constexpr float k_up = 0.55F;
  constexpr float k_down = 0.80F;
  return smooth(age / k_up) * smooth((seconds + k_down - age) / k_down);
}

// Two chants chase each other round the oval.
auto bearing_of(const QVector3D& seat) -> float {
  return 2.0F * std::atan2(seat.x(), seat.z());
}

} // namespace

void StreetMood::begin_frame(const Engine::Core::World* snapshot,
                             const Game::Systems::OwnerRegistry* owners,
                             ArenaView games) {
  using namespace Engine::Core;
  // The rendered snapshot may be replaced each frame. Only a new simulation
  // or a rewind should empty the stands of reactions to the previous bout.
  if (m_games_world != games.world || games.time < m_last_time) {
    m_games_world = games.world;
    ++m_games;
    m_fighters.clear();
    m_blows_seen.clear();
    m_slaughter.clear();
    m_cheers = {};
    m_victory.reset();
    m_focus.reset();
  }
  m_general.reset();
  m_swing = 0.0F;
  m_cheer = 0.0F;
  m_soldiers.clear();
  m_dead.clear();
  WorldView::snapshot_enemies(owners, m_enemies);
  if (snapshot == nullptr) {
    return;
  }
  std::vector<Fighter> fighters;
  for (auto [id, unit, transform] :
       snapshot->view<const UnitComponent, const TransformComponent>()) {
    if (unit.health <= 0 || !Game::Units::is_combatant_spawn(unit.spawn_type)) {
      continue;
    }
    QVector3D const place(
        transform.position.x, transform.position.y, transform.position.z);
    m_soldiers.push_back({place, unit.owner_id});
    auto const* commander = snapshot->try_get<CommanderComponent>(id);
    if (games.world != nullptr) {
      fighters.push_back({.id = id,
                          .position = place,
                          .health = unit.health,
                          .max_health = unit.max_health,
                          .challenger = unit.owner_id != games.player,
                          .commander = commander != nullptr});
    }
    if (commander != nullptr && commander->fpv_controlled) {
      m_general = place + QVector3D(0.0F, commander->jump_height_offset, 0.0F);
      auto const* action = snapshot->try_get<RpgCommanderActionComponent>(id);
      m_swing = swing_of(action);
      m_cheer = cheer_of(action);
    }
  }
  if (games.world) {
    watch_bout(std::move(fighters), games.time);
    watch_the_dead(*snapshot, games.time);
    m_last_time = games.time;
  }
}

void StreetMood::watch_bout(std::vector<Fighter> now, float time) {
  // One of a band is worth half as much noise as a champion.
  const auto weight = [](const Fighter& fighter) {
    return fighter.commander ? 1.0F : 0.5F;
  };
  const auto cheer = [&](const Fighter& fighter, float strength, float duration) {
    std::rotate(m_cheers.begin(), m_cheers.begin() + 1, m_cheers.end());
    m_cheers.back() = {fighter.position, time, strength, duration};
  };
  const auto stands = [](const std::vector<Fighter>& them, Engine::Core::EntityID id) {
    return std::ranges::find(them, id, &Fighter::id);
  };
  QVector3D centre;
  int commanders = 0;
  for (const auto& fighter : now) {
    if (fighter.commander) {
      centre += fighter.position;
      ++commanders;
    }
    const auto previous = stands(m_fighters, fighter.id);
    if (previous == m_fighters.end()) {
      if (fighter.commander) {
        cheer(fighter, 1.0F, 2.4F);
      }
    } else if (fighter.health < previous->health) {
      // A scratch brings a few to their feet, a great blow nearly everybody.
      const float share = static_cast<float>(previous->health - fighter.health) /
                          static_cast<float>(std::max(fighter.max_health, 1)) *
                          weight(fighter);
      cheer(fighter,
            std::min(0.30F + 9.0F * share, 0.95F * weight(fighter)),
            std::min(0.7F + 10.0F * share, 4.0F));
    }
  }
  if (commanders > 0) {
    centre /= static_cast<float>(commanders);
    const float follow = 1.0F - std::exp(-5.0F * (time - m_last_time));
    m_focus = m_focus ? *m_focus + (centre - *m_focus) * follow : centre;
  }
  const bool beaten = std::ranges::none_of(now, &Fighter::challenger);
  for (const auto& previous : m_fighters) {
    if (stands(now, previous.id) != now.end()) {
      continue;
    }
    cheer(previous, 0.95F * weight(previous), 4.0F * weight(previous));
    if (previous.challenger && beaten && commanders > 0) {
      m_victory = time;
    }
  }
  m_fighters = std::move(now);
}

void StreetMood::watch_the_dead(const Engine::Core::World& snapshot, float time) {
  using namespace Engine::Core;
  // Higher over the sand than this there are only the benches.
  constexpr float k_on_the_stands = 1.2F;
  constexpr std::size_t k_remembered = 512;
  const float sand = m_focus ? m_focus->y() : 0.0F;
  for (auto [id, unit, transform] :
       snapshot.view<const UnitComponent, const TransformComponent>()) {
    if (unit.health <= 0 || unit.nation_id != Game::Systems::NationID::IronSepulcher) {
      continue;
    }
    const auto& at = transform.position;
    if (at.y - sand > k_on_the_stands) {
      m_dead.emplace_back(at.x, at.y, at.z);
    }
    const auto* rage = snapshot.try_get<RampagerComponent>(id);
    if (rage == nullptr) {
      m_blows_seen.erase(id);
      continue;
    }
    auto& seen = m_blows_seen[id];
    if (rage->blows > seen && m_slaughter.size() < k_remembered) {
      m_slaughter.push_back({.place = {rage->x, rage->y, rage->z}, .time = time});
    }
    seen = rage->blows;
  }
}

auto StreetMood::nearest_dead(const QVector3D& place) const
    -> std::optional<QVector3D> {
  const auto nearest = std::ranges::min_element(
      m_dead, {}, [&](const QVector3D& he) { return (he - place).lengthSquared(); });
  return nearest != m_dead.end() ? std::optional(*nearest) : std::nullopt;
}

auto StreetMood::terror(const QVector3D& place) const -> QVector3D {
  constexpr float k_at_arms_length = 2.0F;
  constexpr float k_out_of_danger = 6.0F;
  const auto he = nearest_dead(place);
  if (!he) {
    return {};
  }
  const QVector3D off = place - *he;
  const float strength =
      smooth((k_out_of_danger - off.length()) / (k_out_of_danger - k_at_arms_length));
  return QVector3D(off.x(), 0.0F, off.z()).normalized() * strength;
}

auto StreetMood::dread(const QVector3D& place) const -> float {
  constexpr float k_everybody = 8.0F;
  constexpr float k_nobody = 46.0F;
  const auto he = nearest_dead(place);
  return he ? std::clamp((k_nobody - (place - *he).length()) / (k_nobody - k_everybody),
                         0.0F,
                         1.0F)
            : 0.0F;
}

auto StreetMood::heat(float at) const -> float {
  float warm = 0.0F;
  for (const auto& cheer : m_cheers) {
    if (cheer.duration > 0.0F && cheer.time <= at) {
      warm += cheer.strength * std::exp((cheer.time - at) / 7.0F);
    }
  }
  return std::min(warm, 1.0F);
}

auto StreetMood::on_his_feet(const Spectator& who, float time) const -> float {
  float up = stands_up(celebration_age(time) - who.lag, k_triumph_seconds);
  for (const auto& cheer : m_cheers) {
    if (cheer.strength <= who.calm) {
      continue;
    }
    // Let the nearest section lead. The upper tiers and the far side follow.
    const float way = (who.seat - cheer.origin).length();
    const float age = time - cheer.time - who.lag - way / k_cheer_speed;
    up = std::max(up, stands_up(age, cheer.duration));
  }
  // Those who are in the mood get up as a chant comes by. It breaks off now and then,
  // and the people sit down again and clap. Ask how warm they were before it came, for
  // nobody changes his mind halfway up.
  const float since =
      std::remainder(k_chant_speed * time - bearing_of(who.seat), k_tau) /
      k_chant_speed;
  const float crest = time - since;
  const float warm = heat(crest - 1.6F);
  const float keen = smooth(0.45F + 0.75F * warm + 0.9F * std::sin(0.23F * crest)) *
                     (0.40F + 0.30F * warm);
  return keen > who.calm ? std::max(up, stands_up(since + 0.7F - who.lag, 0.6F)) : up;
}

auto StreetMood::applause(const QVector3D& seat, float time) const -> float {
  return std::clamp(0.75F * heat(time) +
                        0.35F * std::sin(0.31F * time + bearing_of(seat)) - 0.15F,
                    0.0F,
                    1.0F);
}

auto StreetMood::step_aside(const QVector3D& place) const -> QVector3D {
  if (!m_general.has_value() || std::abs(m_general->y() - place.y()) > k_elbow_room) {
    return {};
  }
  QVector3D away = place - *m_general;
  away.setY(0.0F);
  float const distance = away.length();
  if (distance >= k_elbow_room || distance < 1.0e-3F) {
    return {};
  }
  return away / distance * k_longest_step * smooth(1.0F - (distance / k_elbow_room));
}

auto StreetMood::flinch(const QVector3D& place) const -> float {
  return m_general.has_value()
             ? m_swing * smooth(1.5F * (1.0F - (flat_distance(place, *m_general) /
                                                k_blade_scare)))
             : 0.0F;
}

auto StreetMood::notice(const QVector3D& place) const -> float {
  return m_general.has_value()
             ? smooth(2.0F *
                      (1.0F - (flat_distance(place, *m_general) / k_notice_metres)))
             : 0.0F;
}

auto StreetMood::arena_cheer(const QVector3D& arena) const -> float {
  // Each sector looks into the bowl. Fade towards the tunnels so fighting
  // in the streets beyond the Colosseum cannot rouse the whole crowd.
  return m_general.has_value()
             ? m_cheer * smooth((24.0F - flat_distance(arena, *m_general)) / 10.0F)
             : 0.0F;
}

auto StreetMood::out_of_doors(const QVector3D& house, int owner_id) const -> float {
  float nearest = k_raid_far;
  for (auto const& soldier : m_soldiers) {
    float const distance = flat_distance(house, soldier.position);
    auto const pair = std::pair{owner_id, soldier.owner_id};
    if (distance < nearest && std::ranges::find(m_enemies, pair) != m_enemies.end()) {
      nearest = distance;
    }
  }
  return smooth((nearest - k_raid_near) / (k_raid_far - k_raid_near));
}

} // namespace Render::GL
