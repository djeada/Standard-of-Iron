// Plays The Salt Road headlessly and watches how every soldier on the field
// behaves, tick by tick: heading and direction jitter, troops shoving idle
// neighbours, units that stand next to an enemy without fighting, units that
// stay stuck on an active order, living units that leave the world, and wave
// units that appear inside the player's sight. SOI_CONDUCT_VERBOSE=1 prints
// every incident.

#include <QString>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <gtest/gtest.h>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "campaign_playthrough_harness.h"
#include "core/component_combat.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/component_structures.h"
#include "core/death_sequence.h"
#include "core/movement_facts.h"
#include "game/systems/movement/command_service.h"
#include "game/units/spawn_type.h"

namespace {

using Engine::Core::EntityID;
using Playthrough::G;
using Playthrough::Mission;
using Playthrough::Plan;
using Playthrough::Step;

constexpr char k_mission_file[] = "assets/missions/the_salt_road.json";

auto verbose() -> bool {
  const char* value = std::getenv("SOI_CONDUCT_VERBOSE");
  return value != nullptr && value[0] != '\0' && value[0] != '0';
}

auto type_name(Game::Units::SpawnType type) -> std::string {
  return std::string(Game::Units::spawn_type_name(type));
}

struct Track {
  Game::Units::SpawnType type{};
  int owner = 0;
  float first_seen = 0.0F;
  float x = 0.0F;
  float z = 0.0F;
  float yaw = 0.0F;
  int last_turn_sign = 0;
  float last_turn_at = -10.0F;
  float moving_seconds = 0.0F;
  int yaw_flips = 0;
  std::deque<std::pair<float, std::pair<float, float>>> window;
  float last_dir_x = 0.0F;
  float last_dir_z = 0.0F;
  float last_dir_at = -10.0F;
  int reversals = 0;
  float goal_x = 0.0F;
  float goal_z = 0.0F;
  bool had_goal = false;
  int goal_changes = 0;
  float idle_shove = 0.0F;
  float passive_seconds = 0.0F;
  float worst_passive = 0.0F;
  float worst_passive_at = 0.0F;
  float stuck_seconds = 0.0F;
  bool stuck_dumped = false;
  float worst_stuck = 0.0F;
  float worst_stuck_at = 0.0F;
  G worst_stuck_where;
  int last_health = 0;
};

struct Totals {
  int units = 0;
  int yaw_flips = 0;
  int reversals = 0;
  int goal_changes = 0;
  float moving_seconds = 0.0F;
  float idle_shove = 0.0F;
  int passive_incidents = 0;
  float worst_passive = 0.0F;
  int stuck_incidents = 0;
  float worst_stuck = 0.0F;
  int vanished_alive = 0;
  int spawned_in_sight = 0;
  int spawned_late = 0;
};

class ConductMonitor {
public:
  void observe(Mission& m, float dt) {
    if (dt <= 0.0F) {
      return;
    }
    auto& world = m.world();
    const float now = m.seconds();
    std::set<EntityID> seen;
    struct Body {
      EntityID id;
      int owner;
      float x;
      float z;
      float vision;
      float radius;
      bool combatant;
      bool troop;
    };
    std::vector<Body> bodies;
    for (auto* entity : world.collect_entities_with<Engine::Core::UnitComponent>()) {
      if (entity == nullptr) {
        continue;
      }
      const auto& unit = *entity->get_component<Engine::Core::UnitComponent>();
      const auto* transform = entity->get_component<Engine::Core::TransformComponent>();
      if (transform == nullptr || !Engine::Core::is_live_entity(*entity)) {
        continue;
      }
      const bool troop = Game::Units::is_troop_spawn(unit.spawn_type) ||
                         unit.spawn_type == Game::Units::SpawnType::SupplyWagon;
      if (!troop) {
        continue;
      }
      bodies.push_back(
          {entity->get_id(),
           unit.owner_id,
           transform->position.x,
           transform->position.z,
           unit.vision_range,
           Game::Systems::CommandService::get_unit_radii(world, entity->get_id()).core,
           Game::Units::is_combatant_spawn(unit.spawn_type),
           troop});
    }

    for (const auto& body : bodies) {
      auto* entity = world.get_entity(body.id);
      const auto& unit = *entity->get_component<Engine::Core::UnitComponent>();
      const auto* transform = entity->get_component<Engine::Core::TransformComponent>();
      seen.insert(body.id);
      auto [it, inserted] = m_tracks.try_emplace(body.id);
      Track& t = it->second;
      if (inserted) {
        t.type = unit.spawn_type;
        t.owner = unit.owner_id;
        t.first_seen = now;
        t.x = body.x;
        t.z = body.z;
        t.yaw = transform->rotation.y;
        t.last_health = unit.health;
        if (now > 1.0F) {
          note_arrival(m, body.id, t, bodies);
        }
        continue;
      }

      const auto* movement = entity->get_component<Engine::Core::MovementComponent>();
      const auto* attack = entity->get_component<Engine::Core::AttackComponent>();
      const auto* target = entity->get_component<Engine::Core::AttackTargetComponent>();
      const auto* morale = entity->get_component<Engine::Core::MoraleComponent>();
      const auto* intent =
          entity->get_component<Engine::Core::PlayerOrderIntentComponent>();
      const auto* facts = entity->get_component<Engine::Core::MovementFactsComponent>();
      const bool has_goal = movement != nullptr && movement->get_has_target();
      const bool fighting =
          (target != nullptr && target->target_id != 0 && m.alive(target->target_id)) ||
          (attack != nullptr && attack->in_melee_lock);
      const bool routing = morale != nullptr && morale->routing;

      const float dx = body.x - t.x;
      const float dz = body.z - t.z;
      const float step = std::hypot(dx, dz);
      const float speed = step / dt;
      if (speed > 0.25F) {
        t.moving_seconds += dt;
      }

      float dyaw = transform->rotation.y - t.yaw;
      while (dyaw > 180.0F) {
        dyaw -= 360.0F;
      }
      while (dyaw < -180.0F) {
        dyaw += 360.0F;
      }
      if (std::abs(dyaw) > 0.75F) {
        const int sign = dyaw > 0.0F ? 1 : -1;
        if (t.last_turn_sign != 0 && sign != t.last_turn_sign &&
            now - t.last_turn_at < 0.5F) {
          ++t.yaw_flips;
          incident("yaw-flip", m, body.id, t, std::abs(dyaw));
        }
        t.last_turn_sign = sign;
        t.last_turn_at = now;
      }

      t.window.push_back({now, {body.x, body.z}});
      while (!t.window.empty() && now - t.window.front().first > 0.3F) {
        t.window.pop_front();
      }
      if (t.window.size() > 2 && now - t.window.front().first > 0.25F) {
        const float wx = body.x - t.window.front().second.first;
        const float wz = body.z - t.window.front().second.second;
        const float travelled = std::hypot(wx, wz);
        const float window_seconds = now - t.window.front().first;
        if (travelled / window_seconds > 0.4F) {
          const float nx = wx / travelled;
          const float nz = wz / travelled;
          if (now - t.last_dir_at < 1.0F &&
              (nx * t.last_dir_x) + (nz * t.last_dir_z) < -0.5F) {
            ++t.reversals;
            incident("reversal", m, body.id, t, 180.0F);
          }
          t.last_dir_x = nx;
          t.last_dir_z = nz;
          t.last_dir_at = now;
        }
      }

      if (has_goal) {
        const float gx = movement->get_goal_x();
        const float gz = movement->get_goal_y();
        if (t.had_goal && !fighting &&
            std::hypot(gx - t.goal_x, gz - t.goal_z) > 1.5F) {
          ++t.goal_changes;
        }
        t.goal_x = gx;
        t.goal_z = gz;
      }
      t.had_goal = has_goal;

      if (facts != nullptr && !has_goal && !fighting) {
        t.idle_shove +=
            std::hypot(facts->steering.contact_push_x, facts->steering.contact_push_z);
      }

      const bool can_fight = body.combatant && attack != nullptr &&
                             unit.spawn_type != Game::Units::SpawnType::Healer &&
                             !entity->has_component<Engine::Core::CommanderComponent>();
      const bool told_to_ignore =
          intent != nullptr && intent->suppress_opportunistic_combat && has_goal;
      bool passive = false;
      if (can_fight && !fighting && !routing && !told_to_ignore) {
        const float reach =
            (attack->can_ranged ? attack->range : attack->melee_range) + 0.75F;
        for (const auto& other : bodies) {
          if (other.owner == body.owner || !m.is_enemy_pair(body.owner, other.owner)) {
            continue;
          }
          if (std::hypot(other.x - body.x, other.z - body.z) <=
              reach + body.radius + other.radius) {
            passive = true;
            break;
          }
        }
      }
      if (passive) {
        t.passive_seconds += dt;
      } else if (t.passive_seconds > 0.0F) {
        close_passive(m, body.id, t, now);
      }

      const bool wants_to_travel =
          has_goal && !fighting &&
          std::hypot(t.goal_x - body.x, t.goal_z - body.z) > 2.0F;
      if (const char* follow = std::getenv("SOI_CONDUCT_FOLLOW");
          follow != nullptr &&
          (std::string(",") + follow + ",").find("," + std::to_string(body.id) + ",") !=
              std::string::npos &&
          std::fmod(now, 0.25F) < dt) {
        std::printf(
            "  [%6.1fs] follow id %llu at (%.2f,%.2f) yaw %.0f goal (%.2f,%.2f) "
            "has_goal=%d pace=%.2f desired=(%.2f,%.2f) steer=(%.2f,%.2f) "
            "accepted=(%.2f,%.2f) state=%s blocked=%u contact=%d push=(%.2f,%.2f)\n",
            now,
            static_cast<unsigned long long>(body.id),
            body.x,
            body.z,
            transform->rotation.y,
            t.goal_x,
            t.goal_z,
            has_goal ? 1 : 0,
            movement != nullptr ? movement->get_declared_group_pace() : 0.0F,
            facts != nullptr ? facts->desired.velocity_x : 0.0F,
            facts != nullptr ? facts->desired.velocity_z : 0.0F,
            facts != nullptr ? facts->steering.velocity_x : 0.0F,
            facts != nullptr ? facts->steering.velocity_z : 0.0F,
            facts != nullptr ? facts->motor.accepted_vx : 0.0F,
            facts != nullptr ? facts->motor.accepted_vz : 0.0F,
            facts != nullptr ? Engine::Core::movement_state_name(facts->progress.state)
                             : "-",
            facts != nullptr ? facts->progress.blocked_steps : 0U,
            facts != nullptr && facts->motor.has_contact ? 1 : 0,
            facts != nullptr ? facts->steering.contact_push_x : 0.0F,
            facts != nullptr ? facts->steering.contact_push_z : 0.0F);
      }
      if (t.stuck_seconds >= 10.0F && !t.stuck_dumped) {
        t.stuck_dumped = true;
        const auto* guard = entity->get_component<Engine::Core::GuardModeComponent>();
        std::printf(
            "  [%6.1fs] stuck-dump %s o%d id %llu at (%.2f,%.2f) goal "
            "(%.2f,%.2f) state=%s rung=%d blocked=%u stalled=%.1f "
            "no_progress=%.1f repaths=%u steer=%d desired=%d speed_lim=%.2f "
            "guard=%d returning=%d hold=%d melee=%d target=%llu "
            "waypoints=%d\n",
            now,
            type_name(t.type).c_str(),
            t.owner,
            static_cast<unsigned long long>(body.id),
            body.x,
            body.z,
            t.goal_x,
            t.goal_z,
            facts != nullptr ? Engine::Core::movement_state_name(facts->progress.state)
                             : "-",
            facts != nullptr ? static_cast<int>(facts->progress.stall.rung) : -1,
            facts != nullptr ? facts->progress.blocked_steps : 0U,
            facts != nullptr ? facts->progress.stall.stalled_seconds : 0.0F,
            facts != nullptr ? facts->progress.no_progress_seconds : 0.0F,
            facts != nullptr ? facts->progress.repath_count : 0U,
            facts != nullptr ? static_cast<int>(facts->steering.result) : -1,
            facts != nullptr && facts->desired.valid ? 1 : 0,
            facts != nullptr ? facts->desired.speed_limit : 0.0F,
            guard != nullptr && guard->active ? 1 : 0,
            guard != nullptr && guard->returning_to_guard_position ? 1 : 0,
            entity->get_component<Engine::Core::HoldModeComponent>() != nullptr &&
                    entity->get_component<Engine::Core::HoldModeComponent>()->active
                ? 1
                : 0,
            attack != nullptr && attack->in_melee_lock ? 1 : 0,
            static_cast<unsigned long long>(target != nullptr ? target->target_id : 0U),
            movement->has_waypoints() ? 1 : 0);
      }
      if (wants_to_travel && step < 0.004F * 60.0F * dt) {
        t.stuck_seconds += dt;
      } else if (wants_to_travel && t.stuck_seconds > 0.0F &&
                 step < 0.01F * 60.0F * dt) {
        t.stuck_seconds += dt;
      } else if (t.stuck_seconds > 0.0F) {
        close_stuck(m, body.id, t, now);
      }

      t.x = body.x;
      t.z = body.z;
      t.yaw = transform->rotation.y;
      t.last_health = unit.health;
    }

    for (auto& [id, t] : m_tracks) {
      if (seen.count(id) > 0 || m_gone.count(id) > 0) {
        continue;
      }
      m_gone.insert(id);
      auto* entity = world.get_entity(id);
      const bool exists = entity != nullptr;
      const auto* unit =
          exists ? entity->get_component<Engine::Core::UnitComponent>() : nullptr;
      const bool died = unit != nullptr && unit->health <= 0;
      const bool dying =
          exists && entity->has_component<Engine::Core::DeathAnimationComponent>();
      if (!died && !dying && t.last_health > 0) {
        ++m_totals.vanished_alive;
        std::printf(
            "  [%6.1fs] VANISHED alive: %s o%d id %llu at (%.1f,%.1f) "
            "exists=%d health=%d pending=%d\n",
            now,
            type_name(t.type).c_str(),
            t.owner,
            static_cast<unsigned long long>(id),
            t.x,
            t.z,
            exists ? 1 : 0,
            unit != nullptr ? unit->health : -1,
            exists && entity->has_component<Engine::Core::PendingRemovalComponent>()
                ? 1
                : 0);
      }
    }
  }

  void finish(Mission& m) {
    const float now = m.seconds();
    for (auto& [id, t] : m_tracks) {
      if (t.passive_seconds > 0.0F) {
        close_passive(m, id, t, now);
      }
      if (t.stuck_seconds > 0.0F) {
        close_stuck(m, id, t, now);
      }
      ++m_totals.units;
      m_totals.yaw_flips += t.yaw_flips;
      m_totals.reversals += t.reversals;
      m_totals.goal_changes += t.goal_changes;
      m_totals.moving_seconds += t.moving_seconds;
      m_totals.idle_shove += t.idle_shove;
      m_totals.worst_passive = std::max(m_totals.worst_passive, t.worst_passive);
      m_totals.worst_stuck = std::max(m_totals.worst_stuck, t.worst_stuck);
    }
  }

  void print(const char* label) const {
    const float minutes = std::max(1.0F / 60.0F, m_totals.moving_seconds / 60.0F);
    std::printf("[conduct] %s units=%d moving=%.0fs yaw_flips=%d (%.1f/moving-min) "
                "reversals=%d (%.2f/moving-min) goal_changes=%d idle_shove=%.1fm "
                "passive=%d worst_passive=%.1fs stuck=%d worst_stuck=%.1fs "
                "vanished_alive=%d spawned_in_sight=%d\n",
                label,
                m_totals.units,
                m_totals.moving_seconds,
                m_totals.yaw_flips,
                static_cast<float>(m_totals.yaw_flips) / minutes,
                m_totals.reversals,
                static_cast<float>(m_totals.reversals) / minutes,
                m_totals.goal_changes,
                m_totals.idle_shove,
                m_totals.passive_incidents,
                m_totals.worst_passive,
                m_totals.stuck_incidents,
                m_totals.worst_stuck,
                m_totals.vanished_alive,
                m_totals.spawned_in_sight);
    std::vector<std::pair<EntityID, const Track*>> ranked;
    for (const auto& [id, t] : m_tracks) {
      ranked.emplace_back(id, &t);
    }
    std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
      return (a.second->yaw_flips + (4 * a.second->reversals)) >
             (b.second->yaw_flips + (4 * b.second->reversals));
    });
    for (std::size_t i = 0; i < std::min<std::size_t>(8, ranked.size()); ++i) {
      const auto& t = *ranked[i].second;
      std::printf("[conduct]   jittery %-16s o%d id %llu yaw_flips=%d reversals=%d "
                  "goal_changes=%d moving=%.0fs shove=%.2fm\n",
                  type_name(t.type).c_str(),
                  t.owner,
                  static_cast<unsigned long long>(ranked[i].first),
                  t.yaw_flips,
                  t.reversals,
                  t.goal_changes,
                  t.moving_seconds,
                  t.idle_shove);
    }
  }

  [[nodiscard]] auto totals() const -> const Totals& { return m_totals; }

private:
  void incident(const char* what, Mission& m, EntityID id, const Track& t, float mag) {
    if (!verbose()) {
      return;
    }
    std::printf("  [%6.1fs] %s %s o%d id %llu at (%.1f,%.1f) %.1f\n",
                m.seconds(),
                what,
                type_name(t.type).c_str(),
                t.owner,
                static_cast<unsigned long long>(id),
                t.x,
                t.z,
                mag);
  }

  void close_passive(Mission& m, EntityID id, Track& t, float now) {
    if (t.passive_seconds >= 1.5F) {
      ++m_totals.passive_incidents;
      if (t.passive_seconds > t.worst_passive) {
        t.worst_passive = t.passive_seconds;
        t.worst_passive_at = now;
      }
      std::printf("  [%6.1fs] PASSIVE %.1fs: %s o%d id %llu at (%.1f,%.1f) with an "
                  "enemy in reach\n",
                  now,
                  t.passive_seconds,
                  type_name(t.type).c_str(),
                  t.owner,
                  static_cast<unsigned long long>(id),
                  t.x,
                  t.z);
    }
    (void)m;
    t.passive_seconds = 0.0F;
  }

  void close_stuck(Mission& m, EntityID id, Track& t, float now) {
    if (t.stuck_seconds >= 5.0F) {
      ++m_totals.stuck_incidents;
      if (t.stuck_seconds > t.worst_stuck) {
        t.worst_stuck = t.stuck_seconds;
        t.worst_stuck_at = now;
        t.worst_stuck_where = {t.x, t.z};
      }
      std::printf("  [%6.1fs] STUCK %.1fs: %s o%d id %llu at (%.1f,%.1f) goal "
                  "(%.1f,%.1f)\n",
                  now,
                  t.stuck_seconds,
                  type_name(t.type).c_str(),
                  t.owner,
                  static_cast<unsigned long long>(id),
                  t.x,
                  t.z,
                  t.goal_x,
                  t.goal_z);
    }
    (void)m;
    t.stuck_seconds = 0.0F;
    t.stuck_dumped = false;
  }

  template <typename Bodies>
  void note_arrival(Mission& m, EntityID id, const Track& t, const Bodies& bodies) {
    float nearest_local = 1.0e9F;
    bool in_sight = false;
    for (const auto& other : bodies) {
      if (other.id == id || other.owner != Playthrough::k_local_owner) {
        continue;
      }
      if (auto known = m_tracks.find(other.id);
          known == m_tracks.end() || known->second.first_seen >= m.seconds()) {
        continue;
      }
      const float d = std::hypot(other.x - t.x, other.z - t.z);
      nearest_local = std::min(nearest_local, d);
      if (d <= other.vision) {
        in_sight = true;
      }
    }
    if (in_sight) {
      ++m_totals.spawned_in_sight;
    }
    std::printf("  [%6.1fs] ARRIVED %s o%d id %llu at (%.1f,%.1f) nearest local "
                "%.1fm%s\n",
                m.seconds(),
                type_name(t.type).c_str(),
                t.owner,
                static_cast<unsigned long long>(id),
                t.x,
                t.z,
                nearest_local,
                in_sight ? " IN SIGHT" : "");
  }

  std::unordered_map<EntityID, Track> m_tracks;
  std::set<EntityID> m_gone;
  Totals m_totals;
};

auto march(std::initializer_list<std::pair<float, G>> legs) -> Plan {
  Plan plan;
  for (const auto& [when, where] : legs) {
    plan.push_back(Step{.label = "attack-move",
                        .when = Playthrough::at(when),
                        .act = [where](Mission& m) {
                          (void)m.attack_move(m.army(), where);
                        }});
  }
  return plan;
}

// Plain moves (no fighting on the way) over the map's ridges, each leg checked
// for troops that never got there.
auto ridge_walk(std::initializer_list<std::pair<float, G>> legs) -> Plan {
  Plan plan;
  G previous{-1.0F, -1.0F};
  for (const auto& [when, where] : legs) {
    plan.push_back(Step{.label = "ridge-move",
                        .when = Playthrough::at(when),
                        .act = [where, previous](Mission& m) {
                          const auto troops = m.army();
                          if (previous.x >= 0.0F) {
                            int short_of = 0;
                            for (const auto id : troops) {
                              if (Mission::distance(m.position(id), previous) > 9.0F) {
                                ++short_of;
                                const G p = m.position(id);
                                std::printf(
                                    "  [%6.1fs] SHORT %s id %llu at (%.1f,%.1f) "
                                    "of (%.0f,%.0f)\n",
                                    m.seconds(),
                                    type_name(m.unit(id)->spawn_type).c_str(),
                                    static_cast<unsigned long long>(id),
                                    p.x,
                                    p.z,
                                    previous.x,
                                    previous.z);
                              }
                            }
                            std::printf("[conduct] ridge leg to (%.0f,%.0f): %d of %zu "
                                        "short\n",
                                        previous.x,
                                        previous.z,
                                        short_of,
                                        troops.size());
                          }
                          (void)m.move(troops, where);
                        }});
    previous = where;
  }
  return plan;
}

class BattlefieldConductTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Systems::GlobalStatsRegistry::instance().clear();
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Map::VisibilityService::instance().reset();
    Game::Systems::GlobalStatsRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
  }

  static auto play(const char* label, Plan plan, float cap) -> Totals {
    Mission mission;
    if (!mission.load_file(QString::fromLatin1(k_mission_file))) {
      ADD_FAILURE() << "the mission did not load: " << mission.error().toStdString();
      return {};
    }
    ConductMonitor monitor;
    mission.set_step_observer(
        [&monitor](Mission& m, float dt) { monitor.observe(m, dt); });
    const auto report = mission.run(std::move(plan), cap);
    monitor.finish(mission);
    std::printf("[conduct] %s %s\n", label, report.line().c_str());
    monitor.print(label);
    return monitor.totals();
  }
};

TEST_F(BattlefieldConductTest, EscortLeftToItself) {
  const auto totals = play("escort", {}, 300.0F);
  EXPECT_EQ(totals.vanished_alive, 0) << "a living unit left the world";
  EXPECT_EQ(totals.stuck_incidents, 0) << "a unit stood on an active order";
  EXPECT_EQ(totals.spawned_in_sight, 0) << "a wave appeared in the player's sight";
}

TEST_F(BattlefieldConductTest, ArmyMarchesWithTheConvoy) {
  const auto totals = play("march",
                           march({{1.5F, {30, 46}},
                                  {25.0F, {40, 40}},
                                  {55.0F, {50, 44}},
                                  {80.0F, {62, 47}},
                                  {115.0F, {72, 42}},
                                  {150.0F, {85, 35}},
                                  {185.0F, {98, 35}}}),
                           300.0F);
  EXPECT_EQ(totals.vanished_alive, 0) << "a living unit left the world";
  EXPECT_EQ(totals.stuck_incidents, 0) << "a unit stood on an active order";
  EXPECT_EQ(totals.spawned_in_sight, 0) << "a wave appeared in the player's sight";
}

TEST_F(BattlefieldConductTest, ArmyCrossesTheRidges) {
  const auto totals = play("ridges",
                           ridge_walk({{1.0F, {15, 32}},
                                       {35.0F, {36, 67}},
                                       {75.0F, {54, 25}},
                                       {120.0F, {82, 67}},
                                       {165.0F, {97, 14}},
                                       {210.0F, {60, 45}}}),
                           240.0F);
  EXPECT_EQ(totals.vanished_alive, 0) << "a living unit left the world";
  EXPECT_EQ(totals.stuck_incidents, 0) << "a unit stood on an active order";
}

} // namespace
