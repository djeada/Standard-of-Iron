#pragma once

// How a patient player fights. The army marches as one body with its commander behind
// it, meets whatever comes near it together, takes one camp at a time and leaves a
// guard at home. His men and his gold go into new companies. Which companies march is
// the only thing it remembers.

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "game/systems/combat_system/combat_utils.h"
#include "game/systems/rockfall_system.h"
#include "tests/core/campaign_playthrough_harness.h"

namespace Playthrough {

struct March {
  // Whose commander is hunted first. The nearest one when nobody is named.
  std::vector<int> order;
  // The companies the general leads.
  std::function<Ids(Mission&)> companies = [](Mission& m) {
    return m.army();
  };
  // Where the army waits, and nowhere once it is time to march.
  std::function<std::optional<G>(Mission&)> waits_at = [](Mission&) {
    return std::optional<G>{};
  };
  // Companies that stay at home, and how many more it takes to relieve the army.
  std::size_t home_guard = 4;
  std::size_t relief = 5;
};

class General {
public:
  General(Mission& mission, const March& march)
      : m(mission)
      , m_march(march)
      , m_home(m.home()) {}

  void draw_up_the_army() {
    const Ids companies = m_march.companies(m);
    m.tag(k_army, m.all_but(companies, nearest_home(companies, m_march.home_guard)));
  }

  void command() {
    relieve_the_army();
    const Ids drawn_up = m.group(k_army);
    const Ids raiders = m.near(m.enemy_troops(), m_home, k_home_radius);
    const Ids guard = m.all_but(m_march.companies(m), drawn_up);
    keep_home(guard, raiders);
    const Ids army = m.all_but(drawn_up, occupy_leaderless_camps(drawn_up));
    if (army.empty()) {
      keep_commander_at(m_home);
      return;
    }
    m_heart = heart_of(army);
    const Ids foes = m.near(m.enemy_troops(), m_heart, k_contact_radius);
    if (const auto stones = stones_above()) {
      draw(*stones, army);
    } else if (!foes.empty()) {
      fight(army, foes);
    } else if (const auto place = called_to(raiders.size() > guard.size())) {
      advance(army, *place);
    } else {
      hunt(army, *quarry());
    }
    keep_commander_at(safest_post());
  }

private:
  static constexpr auto k_army = "army";
  static constexpr float k_home_radius = 35.0F;
  static constexpr float k_rescue_distance = 200.0F;
  static constexpr float k_contact_radius = 34.0F;
  static constexpr float k_body_radius = 24.0F;
  static constexpr float k_leash = 12.0F;
  static constexpr float k_straggler_distance = 150.0F;
  static constexpr float k_commander_gap = 13.0F;
  static constexpr float k_quarry_reach = 24.0F;
  static constexpr float k_storm_distance = 50.0F;
  static constexpr float k_yard_radius = 4.0F;
  static constexpr std::size_t k_broken = 3;

  // A broken army goes home, and whoever of it stands there fills up the guard. The
  // companies at home march once they are enough, and all of them when nobody else is
  // coming.
  void relieve_the_army() {
    Ids army = m.group(k_army);
    if (army.size() < k_broken) {
      army.clear();
    }
    const bool last_men = army.empty() && !m.in_training();
    Ids spare = m.all_but(m_march.companies(m), army);
    if (spare.size() < m_march.home_guard) {
      army = m.all_but(army,
                       nearest_home(m.near(army, m_home, k_home_radius),
                                    m_march.home_guard - spare.size()));
      spare = m.all_but(m_march.companies(m), army);
    }
    const Ids relief =
        m.all_but(spare, nearest_home(spare, last_men ? 0 : m_march.home_guard));
    if (last_men || relief.size() >= m_march.relief) {
      army.insert(army.end(), relief.begin(), relief.end());
    }
    m.tag(k_army, army);
  }

  void keep_home(const Ids& guard, const Ids& raiders) {
    const auto raider = m.nearest(raiders, m_home);
    bring(guard, raider ? m.position(*raider) : m_home);
  }

  // Idle companies walk to the place, ready to fight, unless they are there already.
  // Whoever comes to a shut gate breaks it down.
  void bring(const Ids& companies, G place, float slack = k_leash) {
    Ids free;
    for (const auto id : companies) {
      const G at = m.position(id);
      if (const auto gate = m.nearest(m.near(gates(), at, k_leash), at)) {
        engage(id, *gate);
      } else {
        free.push_back(id);
      }
    }
    const Ids idle = m.idle(free);
    m.attack_move(m.all_but(idle, m.near(idle, place, slack)), place);
  }

  // Stones the enemy can still roll down the ramp in front of the army, with no wall in
  // between.
  auto stones_above() -> std::optional<G> {
    const auto* rockfall = m.world().get_system<Game::Systems::RockfallSystem>();
    for (std::size_t i = 0; i < rockfall->trap_count(); ++i) {
      const auto cache = rockfall->trap(i);
      if (cache.hill_cache && !cache.spent && m.is_enemy_owner(cache.owner_id) &&
          Mission::distance(m_heart, m.to_grid(cache.target_world)) <
              k_contact_radius &&
          !Game::Systems::Combat::structure_separates_positions(m.to_world(m_heart),
                                                                cache.target_world)) {
        return m.to_grid(cache.release_world);
      }
    }
    return std::nullopt;
  }

  // One company climbs to the stones, and they roll or are his. The rest wait below.
  void draw(G stones, const Ids& army) {
    const Ids climber{*m.nearest(army, stones)};
    bring(climber, stones, Game::Systems::k_rockfall_claim_radius * 0.5F);
    halt(m.all_but(army, climber));
  }

  // Home when it is in danger or nobody is left to hunt, and the place to wait at while
  // there is one.
  auto called_to(bool home_in_danger) -> std::optional<G> {
    if ((home_in_danger && Mission::distance(m_heart, m_home) < k_rescue_distance) ||
        !quarry()) {
      return m_home;
    }
    return m_march.waits_at(m);
  }

  auto quarry() -> std::optional<EntityID> {
    const Ids commanders = m.enemy_commanders();
    for (const int owner : m_march.order) {
      for (const auto id : commanders) {
        if (m.unit(id)->owner_id == owner) {
          return id;
        }
      }
    }
    return m.nearest(commanders, m_heart);
  }

  auto leaderless_camps() -> Ids {
    Ids camps;
    for (const auto id : m.enemy_barracks()) {
      if (m.was_enemy_camp(id) && !m.commander_alive(m.unit(id)->owner_id)) {
        camps.push_back(id);
      }
    }
    return camps;
  }

  // One company walks into every camp whose commander is dead, and the army goes on.
  auto occupy_leaderless_camps(const Ids& companies) -> Ids {
    Ids detached;
    for (const auto camp : leaderless_camps()) {
      const G yard = m.position(camp);
      if (const auto company = m.nearest(m.all_but(companies, detached), yard)) {
        if (Mission::distance(m.position(*company), yard) > k_yard_radius) {
          m.move(m.idle({*company}), yard);
        }
        detached.push_back(*company);
      }
    }
    return detached;
  }

  // Outside the camp the army gathers. Then everybody goes for the commander at once.
  void hunt(const Ids& army, EntityID commander) {
    const G camp = m.position(commander);
    if (Mission::distance(m_heart, camp) > k_storm_distance) {
      advance(army, camp);
      return;
    }
    for (const auto id : close_up(army)) {
      if (!busy_with_men(id)) {
        engage(id, commander);
      }
    }
  }

  // Those who fight beside each other. The others hurry to them.
  auto close_up(const Ids& army) -> Ids {
    Ids together = m.near(army, m_heart, k_contact_radius);
    m.attack_move(m.idle(m.all_but(army, together)), m_heart);
    return together;
  }

  void fight(const Ids& army, const Ids& foes) {
    const auto commander = quarry();
    for (const auto id : close_up(army)) {
      const G at = m.position(id);
      const bool commander_near =
          commander && Mission::distance(at, m.position(*commander)) < k_quarry_reach &&
          m.near(foes, at, k_leash * 0.5F).empty();
      const EntityID prey = commander_near ? *commander : *m.nearest(foes, at);
      if (!busy_with_men(id) || commander_near) {
        engage(id, prey);
      }
    }
  }

  // Nobody is called off a gate he is breaking down.
  void engage(EntityID id, EntityID prey) {
    const auto current = m.prey_of(id);
    if (current != prey &&
        !(current && m.unit(*current)->spawn_type == SpawnType::WallGate)) {
      m.attack({id}, prey);
    }
  }

  auto busy_with_men(EntityID id) -> bool {
    const auto prey = m.prey_of(id);
    return prey && !Game::Units::is_building_spawn(m.unit(*prey)->spawn_type);
  }

  // Whoever is ahead waits for the body, and the body for whoever is close behind.
  // Nobody waits under a tower.
  void advance(const Ids& army, G goal) {
    const Ids body = m.near(army, m_heart, k_body_radius);
    const Ids strayed = m.near(m.all_but(army, body), m_heart, k_straggler_distance);
    const Ids ahead = m.near(strayed, goal, Mission::distance(m_heart, goal));
    const bool gathered = m.all_but(strayed, ahead).size() * 3 <= body.size();
    Ids waiting = ahead;
    if (!gathered) {
      waiting.insert(waiting.end(), body.begin(), body.end());
    }
    std::erase_if(waiting, [&](EntityID id) { return under_a_tower(m.position(id)); });
    halt(waiting);
    bring(m.all_but(army, waiting), gathered ? goal : m_heart);
  }

  void halt(const Ids& companies) {
    for (const auto id : m.all_but(companies, m.idle(companies))) {
      if (!busy_with_men(id)) {
        m.move({id}, m.position(id));
      }
    }
  }

  // Near enough to rally the men, out of reach of every tower and as far from the
  // enemy as that allows.
  auto safest_post() -> G {
    const float way_home = Mission::distance(m_heart, m_home);
    for (float gap = k_commander_gap; gap < way_home; gap += k_commander_gap) {
      std::vector<G> posts = ring(m_heart, gap);
      std::erase_if(posts, [&](G post) { return under_a_tower(post); });
      if (!posts.empty()) {
        return *std::ranges::max_element(posts, {}, [&](G post) {
          return std::pair(room_around(post), -Mission::distance(post, m_home));
        });
      }
    }
    return m_home;
  }

  static auto ring(G centre, float radius) -> std::vector<G> {
    constexpr int k_directions = 12;
    std::vector<G> places;
    for (int i = 0; i < k_directions; ++i) {
      const float angle =
          2.0F * std::numbers::pi_v<float> * static_cast<float>(i) / k_directions;
      places.push_back({centre.x + (radius * std::cos(angle)),
                        centre.z + (radius * std::sin(angle))});
    }
    return places;
  }

  // How far the nearest enemy is, as far as it matters.
  auto room_around(G place) -> float {
    const auto foe = m.nearest(m.enemy_troops(), place);
    return foe ? std::min(Mission::distance(m.position(*foe), place), k_contact_radius)
               : k_contact_radius;
  }

  auto under_a_tower(G place) -> bool {
    return !m.collect([&](EntityID id, const Engine::Core::UnitComponent& u) {
               return u.spawn_type == SpawnType::DefenseTower &&
                      m.is_enemy_owner(u.owner_id) &&
                      Mission::distance(m.position(id), place) <=
                          m.world().try_get<Engine::Core::AttackComponent>(id)->range;
             }).empty();
  }

  // Badly wounded he goes home.
  void keep_commander_at(G post) {
    for (const auto id : m.commander()) {
      const auto* commander = m.unit(id);
      const G place = commander->health * 2 < commander->max_health ? m_home : post;
      if (Mission::distance(m.destination(id).value_or(m.position(id)), place) >
          k_leash * 0.5F) {
        m.move({id}, place);
      }
    }
  }

  // The middle of the thickest crowd, so that stragglers do not drag it about.
  auto heart_of(const Ids& army) -> G {
    Ids best;
    for (const auto id : army) {
      Ids crowd = m.near(army, m.position(id), k_body_radius);
      if (crowd.size() > best.size()) {
        best = std::move(crowd);
      }
    }
    return m.centroid(best);
  }

  auto nearest_home(Ids ids, std::size_t count) -> Ids {
    std::ranges::sort(ids, {}, [&](EntityID id) {
      return Mission::distance(m.position(id), m_home);
    });
    ids.resize(std::min(ids.size(), count));
    return ids;
  }

  auto gates() -> Ids {
    return m.collect([this](EntityID, const Engine::Core::UnitComponent& u) {
      return u.spawn_type == SpawnType::WallGate && m.is_enemy_owner(u.owner_id);
    });
  }

  Mission& m;
  const March& m_march;
  G m_home;
  G m_heart;
};

// Citizens for as many men as the camps hold, Gauls for as much gold as there is.
inline auto fill_the_ranks() -> Step {
  return {"fill the ranks",
          always(),
          [](Mission& m) {
            m.recruit(Game::Units::TroopType::Swordsman);
            m.recruit(Game::Units::TroopType::Swordsman,
                      Game::Systems::NationID::Gauls);
          },
          3.0F};
}

// The steps of a general who follows these orders while `when` holds.
inline auto general(March march,
                    std::function<bool(Mission&)> when = always()) -> Plan {
  auto orders = std::make_shared<const March>(std::move(march));
  return {{"draw up the army",
           when,
           [orders](Mission& m) {
             General(m, *orders).draw_up_the_army();
           }},
          {"march as one body, one camp at a time",
           when,
           [orders](Mission& m) { General(m, *orders).command(); },
           2.0F}};
}

inline auto operator+(Plan plan, Plan more) -> Plan {
  std::ranges::move(more, std::back_inserter(plan));
  return plan;
}

} // namespace Playthrough
