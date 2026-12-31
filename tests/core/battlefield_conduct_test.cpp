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
#include <initializer_list>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "app/commander/commander_control_controller.h"
#include "campaign_playthrough_harness.h"
#include "core/component_combat.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/component_presentation.h"
#include "core/component_structures.h"
#include "core/death_sequence.h"
#include "core/movement_facts.h"
#include "game/commander/commander_handoff.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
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
  float last_hurt_at = -100.0F;
  float oblivious_seconds = 0.0F;
};

// One soldier of a company, watched on his own: the troop-level tracks above
// cannot see ten men of one unit bunched on a rock and twitching in place.
struct SoldierTrack {
  float x = 0.0F;
  float z = 0.0F;
  float yaw = 0.0F;
  bool seen = false;
  int last_turn_sign = 0;
  float last_turn_at = -10.0F;
  int yaw_flips = 0;
  // Distance walked against distance covered over the last two seconds.
  std::deque<std::pair<float, std::pair<float, float>>> trail;
  float trail_length = 0.0F;
  float dither_seconds = 0.0F;
  float worst_dither = 0.0F;
  float bunched_seconds = 0.0F;
  float worst_bunched = 0.0F;
  float stranded_seconds = 0.0F;
  float worst_stranded = 0.0F;
  float last_step_x = 0.0F;
  float last_step_z = 0.0F;
  int step_reversals = 0;
  bool unit_moved = false;
};

struct Totals {
  int soldiers = 0;
  int soldier_yaw_flips = 0;
  int soldier_step_reversals = 0;
  // Heading flips by what the company was doing: fighting, marching, standing.
  int flips_by_state[3] = {0, 0, 0};
  int reversals_by_state[3] = {0, 0, 0};
  float seconds_by_state[3] = {0.0F, 0.0F, 0.0F};
  float soldier_seconds = 0.0F;
  float dither_seconds = 0.0F;
  int dither_incidents = 0;
  float bunched_seconds = 0.0F;
  int bunched_incidents = 0;
  float stranded_seconds = 0.0F;
  int stranded_incidents = 0;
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
  int oblivious_incidents = 0;
  float worst_oblivious = 0.0F;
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
          intent != nullptr && intent->keeps_to_the_walk() && has_goal;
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

      // Struck and still going about its business: a unit that lost men in the
      // last two seconds yet has picked no one to fight.
      if (unit.health < t.last_health) {
        t.last_hurt_at = now;
      }
      const bool oblivious = can_fight && !fighting && !routing && !told_to_ignore &&
                             now - t.last_hurt_at < 2.0F;
      if (oblivious) {
        t.oblivious_seconds += dt;
      } else if (t.oblivious_seconds > 0.0F) {
        close_oblivious(body.id, t, now);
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
      if (const char* map_at = std::getenv("SOI_CONDUCT_MAP"); map_at != nullptr) {
        unsigned long long want = 0;
        float when = 0.0F;
        if (std::sscanf(map_at, "%llu,%f", &want, &when) == 2 && want == body.id &&
            now >= when && now < when + dt * 1.5F) {
          auto* grid = Game::Systems::NavGrid::get_pathfinder();
          std::printf("MAP unit %llu at (%.2f,%.2f) goal (%.2f,%.2f) rows z from %.1f, "
                      "cols x from %.1f, 0.5 m\n",
                      want,
                      body.x,
                      body.z,
                      t.goal_x,
                      t.goal_z,
                      body.z - 7.0F,
                      body.x - 9.0F);
          for (float z = body.z - 7.0F; z <= body.z + 7.0F; z += 0.5F) {
            for (float x = body.x - 9.0F; x <= body.x + 14.0F; x += 0.5F) {
              const bool walk = grid->is_world_position_walkable(
                  QVector3D(x, 0.0F, z),
                  Game::Systems::Pathfinding::Passability::Light);
              const bool me =
                  std::abs(x - body.x) < 0.26F && std::abs(z - body.z) < 0.26F;
              const bool goal =
                  std::abs(x - t.goal_x) < 0.26F && std::abs(z - t.goal_z) < 0.26F;
              std::putchar(me ? '@' : goal ? 'G' : walk ? '.' : '#');
            }
            std::printf("  z=%.1f\n", z);
          }
        }
      }
      if (t.stuck_seconds >= 10.0F && !t.stuck_dumped) {
        t.stuck_dumped = true;
        const auto* guard = entity->get_component<Engine::Core::GuardModeComponent>();
        std::printf(
            "  [%6.1fs] stuck-dump %s o%d id %llu at (%.2f,%.2f) goal "
            "(%.2f,%.2f) state=%s rung=%d blocked=%u stalled=%.1f "
            "repaths=%u steer=%d desired=%d speed_lim=%.2f "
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
            facts != nullptr ? facts->progress.stalled_seconds : 0.0F,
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
            movement->get_has_target() ? 1 : 0);
      }
      if (wants_to_travel && step < 0.004F * 60.0F * dt) {
        t.stuck_seconds += dt;
      } else if (wants_to_travel && t.stuck_seconds > 0.0F &&
                 step < 0.01F * 60.0F * dt) {
        t.stuck_seconds += dt;
      } else if (t.stuck_seconds > 0.0F) {
        close_stuck(m, body.id, t, now);
      }

      observe_soldiers(m, body.id, t, *entity, dt, now);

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
      if (t.oblivious_seconds > 0.0F) {
        close_oblivious(id, t, now);
      }
      ++m_totals.units;
      for (auto& [key, st] : m_soldiers) {
        if (key.first != id) {
          continue;
        }
        close_soldier(key.first, key.second, t, st, now);
        ++m_totals.soldiers;
        m_totals.soldier_yaw_flips += st.yaw_flips;
        m_totals.soldier_step_reversals += st.step_reversals;
      }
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
                "vanished_alive=%d spawned_in_sight=%d oblivious=%d "
                "worst_oblivious=%.1fs\n",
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
                m_totals.spawned_in_sight,
                m_totals.oblivious_incidents,
                m_totals.worst_oblivious);
    const float soldier_minutes =
        std::max(1.0F / 60.0F, m_totals.soldier_seconds / 60.0F);
    std::printf("[conduct] %s soldiers=%d watched=%.0fs yaw_flips=%d (%.2f/min) "
                "step_reversals=%d (%.2f/min) DITHER=%d (%.0fs) BUNCHED=%d (%.0fs) "
                "STRANDED=%d (%.0fs)\n",
                label,
                m_totals.soldiers,
                m_totals.soldier_seconds,
                m_totals.soldier_yaw_flips,
                static_cast<float>(m_totals.soldier_yaw_flips) / soldier_minutes,
                m_totals.soldier_step_reversals,
                static_cast<float>(m_totals.soldier_step_reversals) / soldier_minutes,
                m_totals.dither_incidents,
                m_totals.dither_seconds,
                m_totals.bunched_incidents,
                m_totals.bunched_seconds,
                m_totals.stranded_incidents,
                m_totals.stranded_seconds);
    static const char* const k_states[3] = {"fighting", "marching", "standing"};
    for (int i = 0; i < 3; ++i) {
      const float state_minutes =
          std::max(1.0F / 60.0F, m_totals.seconds_by_state[i] / 60.0F);
      std::printf("[conduct] %s   %-8s %6.0f soldier-s yaw_flips=%d (%.1f/min) "
                  "step_reversals=%d (%.1f/min)\n",
                  label,
                  k_states[i],
                  m_totals.seconds_by_state[i],
                  m_totals.flips_by_state[i],
                  static_cast<float>(m_totals.flips_by_state[i]) / state_minutes,
                  m_totals.reversals_by_state[i],
                  static_cast<float>(m_totals.reversals_by_state[i]) / state_minutes);
    }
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

  void observe_soldiers(Mission& m,
                        EntityID id,
                        const Track& t,
                        Engine::Core::Entity& entity,
                        float dt,
                        float now) {
    const auto* formation =
        entity.get_component<Engine::Core::FormationPresentationComponent>();
    if (formation == nullptr || formation->soldiers.size() < 2) {
      return;
    }
    const auto* attack = entity.get_component<Engine::Core::AttackComponent>();
    const auto* target = entity.get_component<Engine::Core::AttackTargetComponent>();
    const bool fighting =
        (target != nullptr && target->target_id != 0 && m.alive(target->target_id)) ||
        (attack != nullptr && attack->in_melee_lock);
    const float spacing = std::max(0.3F, formation->spacing);
    float company_reach = 0.0F;
    for (const auto& slot :
         Game::Systems::FormationCombat::resolve_layout(entity).all_slots) {
      company_reach = std::max(company_reach, std::hypot(slot.local_x, slot.local_z));
    }
    for (const auto& soldier : formation->soldiers) {
      if (!soldier.alive || !soldier.world_motion_valid) {
        continue;
      }
      auto& st = m_soldiers[{id, soldier.slot_index}];
      if (!st.seen) {
        st.seen = true;
        st.x = soldier.world_x;
        st.z = soldier.world_z;
        st.yaw = soldier.world_yaw;
        continue;
      }
      m_totals.soldier_seconds += dt;
      const auto* unit_movement =
          entity.get_component<Engine::Core::MovementComponent>();
      const int state =
          fighting
              ? 0
              : (unit_movement != nullptr && unit_movement->get_has_target() ? 1 : 2);
      m_totals.seconds_by_state[state] += dt;
      if (const char* follow = std::getenv("SOI_CONDUCT_FOLLOW_SOLDIER");
          follow != nullptr && (std::string(",") + follow + ",")
                                       .find("," + std::to_string(id) + ":" +
                                             std::to_string(soldier.slot_index) +
                                             ",") != std::string::npos) {
        const auto* transform =
            entity.get_component<Engine::Core::TransformComponent>();
        const float yaw = transform->rotation.y * 3.14159265F / 180.0F;
        const float slot_x = transform->position.x + (soldier.local_x * std::cos(yaw)) +
                             (soldier.local_z * std::sin(yaw));
        const float slot_z = transform->position.z - (soldier.local_x * std::sin(yaw)) +
                             (soldier.local_z * std::cos(yaw));
        std::printf(
            "  [%7.2fs] soldier %llu:%d at (%.3f,%.3f) yaw %.0f vel (%.2f,%.2f) "
            "local (%.2f,%.2f) slotw (%.2f,%.2f) unit (%.2f,%.2f) uyaw %.0f "
            "crowd (%.2f,%.2f) stranded %.2f blocked=%d reforming=%d turning=%d "
            "action=%d fighting=%d scale=%.3f target_scale=%.3f goal=%d\n",
            now,
            static_cast<unsigned long long>(id),
            soldier.slot_index,
            soldier.world_x,
            soldier.world_z,
            soldier.world_yaw,
            soldier.world_velocity_x,
            soldier.world_velocity_z,
            soldier.local_x,
            soldier.local_z,
            slot_x,
            slot_z,
            transform->position.x,
            transform->position.z,
            transform->rotation.y,
            soldier.crowd_offset_x,
            soldier.crowd_offset_z,
            soldier.held_seconds,
            soldier.relocation_blocked ? 1 : 0,
            soldier.reforming ? 1 : 0,
            soldier.turning ? 1 : 0,
            static_cast<int>(soldier.action),
            fighting ? 1 : 0,
            entity.get_component<Engine::Core::MovementFactsComponent>() != nullptr
                ? entity.get_component<Engine::Core::MovementFactsComponent>()
                      ->traversal.lateral_scale
                : -1.0F,
            entity.get_component<Engine::Core::UnitTraversalLayoutStateComponent>() !=
                    nullptr
                ? entity
                      .get_component<Engine::Core::UnitTraversalLayoutStateComponent>()
                      ->target_lateral_scale
                : -1.0F,
            entity.get_component<Engine::Core::MovementComponent>() != nullptr &&
                    entity.get_component<Engine::Core::MovementComponent>()
                        ->get_has_target()
                ? 1
                : 0);
      }
      const auto probe = [&](const char* reason) {
        std::printf(
            "[conduct-probe] %s t=%.2f id=%llu:%d state=%d pos=(%.3f,%.3f) "
            "unit=(%.2f,%.2f) goal=(%.3f,%.3f) route=(%.3f,%.3f) rejoin=%d "
            "hold=%.2f held=%.2f blocked=%d yaw=%.1f v=(%.2f,%.2f) "
            "crowd=(%.2f,%.2f) astray=%.2f flips=%d reversals=%d\n",
            reason, now, static_cast<unsigned long long>(id), soldier.slot_index,
            state, soldier.world_x, soldier.world_z, t.x, t.z, soldier.goal_x,
            soldier.goal_z, soldier.route_x, soldier.route_z, int(soldier.rejoining),
            soldier.route_hold, soldier.held_seconds, int(soldier.relocation_blocked),
            soldier.world_yaw, soldier.world_velocity_x, soldier.world_velocity_z,
            soldier.crowd_offset_x, soldier.crowd_offset_z, st.stranded_seconds,
            st.yaw_flips, st.step_reversals);
      };
      const float step_x = soldier.world_x - st.x;
      const float step_z = soldier.world_z - st.z;
      const float step = std::hypot(step_x, step_z);

      float dyaw = soldier.world_yaw - st.yaw;
      while (dyaw > 180.0F) {
        dyaw -= 360.0F;
      }
      while (dyaw < -180.0F) {
        dyaw += 360.0F;
      }
      if (std::abs(dyaw) > 1.0F) {
        const int sign = dyaw > 0.0F ? 1 : -1;
        if (st.last_turn_sign != 0 && sign != st.last_turn_sign &&
            now - st.last_turn_at < 0.4F) {
          ++st.yaw_flips;
          ++m_totals.flips_by_state[state];
          soldier_incident("soldier-yaw-flip", m, id, soldier.slot_index, t, soldier);
        }
        st.last_turn_sign = sign;
        st.last_turn_at = now;
      }
      if (step > 0.012F) {
        const float last = std::hypot(st.last_step_x, st.last_step_z);
        if (last > 0.012F &&
            ((step_x * st.last_step_x) + (step_z * st.last_step_z)) / (step * last) <
                -0.5F) {
          ++st.step_reversals;
          if (st.step_reversals % 100 == 0) {
            probe("reversal");
          }
          ++m_totals.reversals_by_state[state];
          soldier_incident(
              "soldier-step-reversal", m, id, soldier.slot_index, t, soldier);
        }
        st.last_step_x = step_x;
        st.last_step_z = step_z;
      }

      st.trail.push_back({now, {soldier.world_x, soldier.world_z}});
      st.trail_length += step;
      while (st.trail.size() > 1 && now - st.trail.front().first > 2.0F) {
        const auto gone = st.trail.front().second;
        st.trail.pop_front();
        const auto next = st.trail.front().second;
        st.trail_length -=
            std::hypot(next.first - gone.first, next.second - gone.second);
      }
      const float covered =
          std::hypot(soldier.world_x - st.trail.front().second.first,
                     soldier.world_z - st.trail.front().second.second);
      const bool dithering = !fighting && now - st.trail.front().first > 1.5F &&
                             st.trail_length > 0.7F && covered < st.trail_length * 0.3F;
      if (dithering) {
        st.dither_seconds += dt;
        m_totals.dither_seconds += dt;
        const auto* um = entity.get_component<Engine::Core::MovementComponent>();
        st.unit_moved = st.unit_moved || (um != nullptr && um->get_has_target());
      } else if (st.dither_seconds > 0.0F) {
        close_dither(id, soldier.slot_index, t, st, now, soldier);
      }

      bool bunched = false;
      for (const auto& other : formation->soldiers) {
        if (!other.alive || !other.world_motion_valid ||
            other.slot_index == soldier.slot_index) {
          continue;
        }
        if (std::hypot(other.world_x - soldier.world_x,
                       other.world_z - soldier.world_z) < spacing * 0.35F) {
          bunched = true;
          break;
        }
      }
      if (bunched && !fighting) {
        st.bunched_seconds += dt;
        m_totals.bunched_seconds += dt;
      } else if (st.bunched_seconds > 0.0F) {
        close_bunched(id, soldier.slot_index, t, st, now, soldier);
      }

      // Out of his company, judged from outside: further from its centre than
      // its ranks reach, whatever the walk itself believes about him.
      // A man standing on the place he was given is where he belongs, even
      // when that place was moved out past the ranks to find free ground.
      const bool at_his_place =
          soldier.goal_valid && std::hypot(soldier.world_x - soldier.goal_x,
                                           soldier.world_z - soldier.goal_z) < 1.0F;
      const bool astray = !fighting && !at_his_place && soldier.elevation <= 0.0F &&
                          !soldier.carried &&
                          std::hypot(soldier.world_x - t.x, soldier.world_z - t.z) >
                              company_reach + 3.0F;
      if (astray) {
        st.stranded_seconds += dt;
        for (const float mark : {2.95F, 5.0F, 12.0F, 30.0F}) {
          if (st.stranded_seconds >= mark && st.stranded_seconds - dt < mark) {
            probe("stray");
          }
        }
      } else if (st.stranded_seconds > 0.0F) {
        close_stranded(id, soldier.slot_index, t, st, now, soldier);
      }

      st.x = soldier.world_x;
      st.z = soldier.world_z;
      st.yaw = soldier.world_yaw;
    }
  }

  void soldier_incident(const char* what,
                        Mission& m,
                        EntityID id,
                        int slot,
                        const Track& t,
                        const Engine::Core::FormationSoldierPresentation& soldier) {
    if (!verbose()) {
      return;
    }
    std::printf("  [%6.1fs] %s %s o%d id %llu slot %d at (%.2f,%.2f)\n",
                m.seconds(),
                what,
                type_name(t.type).c_str(),
                t.owner,
                static_cast<unsigned long long>(id),
                slot,
                soldier.world_x,
                soldier.world_z);
  }

  void close_dither(EntityID id,
                    int slot,
                    const Track& t,
                    SoldierTrack& st,
                    float now,
                    const Engine::Core::FormationSoldierPresentation& soldier) {
    if (st.dither_seconds >= 1.0F) {
      ++m_totals.dither_incidents;
      st.worst_dither = std::max(st.worst_dither, st.dither_seconds);
      std::printf("  [%6.1fs] DITHER %.1fs: %s o%d id %llu slot %d at (%.2f,%.2f) "
                  "unit at (%.2f,%.2f) unit_goal=%d\n",
                  now,
                  st.dither_seconds,
                  type_name(t.type).c_str(),
                  t.owner,
                  static_cast<unsigned long long>(id),
                  slot,
                  soldier.world_x,
                  soldier.world_z,
                  t.x,
                  t.z,
                  st.unit_moved ? 1 : 0);
    }
    st.dither_seconds = 0.0F;
    st.unit_moved = false;
  }

  void close_bunched(EntityID id,
                     int slot,
                     const Track& t,
                     SoldierTrack& st,
                     float now,
                     const Engine::Core::FormationSoldierPresentation& soldier) {
    if (st.bunched_seconds >= 3.0F) {
      ++m_totals.bunched_incidents;
      st.worst_bunched = std::max(st.worst_bunched, st.bunched_seconds);
      std::printf("  [%6.1fs] BUNCHED %.1fs: %s o%d id %llu slot %d at (%.2f,%.2f) "
                  "unit at (%.2f,%.2f)\n",
                  now,
                  st.bunched_seconds,
                  type_name(t.type).c_str(),
                  t.owner,
                  static_cast<unsigned long long>(id),
                  slot,
                  soldier.world_x,
                  soldier.world_z,
                  t.x,
                  t.z);
    }
    st.bunched_seconds = 0.0F;
  }

  void close_stranded(EntityID id,
                      int slot,
                      const Track& t,
                      SoldierTrack& st,
                      float now,
                      const Engine::Core::FormationSoldierPresentation& soldier) {
    if (st.stranded_seconds >= 3.0F) {
      ++m_totals.stranded_incidents;
      m_totals.stranded_seconds += st.stranded_seconds;
      st.worst_stranded = std::max(st.worst_stranded, st.stranded_seconds);
      std::printf("  [%6.1fs] STRANDED %.1fs: %s o%d id %llu slot %d at (%.2f,%.2f) "
                  "unit at (%.2f,%.2f)\n",
                  now,
                  st.stranded_seconds,
                  type_name(t.type).c_str(),
                  t.owner,
                  static_cast<unsigned long long>(id),
                  slot,
                  soldier.world_x,
                  soldier.world_z,
                  t.x,
                  t.z);
    }
    st.stranded_seconds = 0.0F;
  }

  void
  close_soldier(EntityID id, int slot, const Track& t, SoldierTrack& st, float now) {
    Engine::Core::FormationSoldierPresentation last;
    last.world_x = st.x;
    last.world_z = st.z;
    if (st.dither_seconds > 0.0F) {
      close_dither(id, slot, t, st, now, last);
    }
    if (st.bunched_seconds > 0.0F) {
      close_bunched(id, slot, t, st, now, last);
    }
    if (st.stranded_seconds > 0.0F) {
      close_stranded(id, slot, t, st, now, last);
    }
  }

  void close_oblivious(EntityID id, Track& t, float now) {
    if (t.oblivious_seconds >= 1.5F) {
      ++m_totals.oblivious_incidents;
      m_totals.worst_oblivious =
          std::max(m_totals.worst_oblivious, t.oblivious_seconds);
      std::printf(
          "  [%6.1fs] OBLIVIOUS %.1fs: %s o%d id %llu at (%.1f,%.1f) losing men "
          "with no target\n",
          now,
          t.oblivious_seconds,
          type_name(t.type).c_str(),
          t.owner,
          static_cast<unsigned long long>(id),
          t.x,
          t.z);
    }
    t.oblivious_seconds = 0.0F;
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
  std::map<std::pair<EntityID, int>, SoldierTrack> m_soldiers;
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

// The player's commander, played by hand: he walks at the nearest raider and
// swings whenever one is in reach, with no guard, dodge or retreat. He runs
// ahead of his escort, so the first ambush is his alone: the opening-fight line
// is what one company costs him and how many swings it takes.
struct CommanderFight {
  int enemy_men_start = 0;
  int enemy_men_end = 0;
  int peak_enemy_men = 0;
  int swings = 0;
  float fighting_seconds = 0.0F;
  float died_at = -1.0F;
  int health_end = 0;
  int health_max = 0;
  int contacts_taken = 0;
};

class CommanderPlayer {
public:
  void observe(Mission& m, float dt) {
    auto& world = m.world();
    const auto ids = m.commander();
    if (ids.empty()) {
      if (m_fight.died_at < 0.0F && m_started) {
        m_fight.died_at = m.seconds();
      }
      return;
    }
    const EntityID id = ids.front();
    auto* entity = world.get_entity(id);
    if (!m_started) {
      m_started = true;
      Game::Commander::begin_control(*entity);
    }
    const auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    m_fight.health_end = unit->health;
    m_fight.health_max = unit->max_health;
    if (const auto* rpg = entity->get_component<Engine::Core::RpgHealthComponent>()) {
      m_fight.contacts_taken =
          static_cast<int>(rpg->taken(Engine::Core::RpgContactOutcome::Damage));
    }

    int enemy_men = 0;
    float best = 1.0e9F;
    float best_x = 0.0F;
    float best_z = 0.0F;
    for (const auto enemy : m.enemy_troops()) {
      auto* other = world.get_entity(enemy);
      const auto* other_unit = other->get_component<Engine::Core::UnitComponent>();
      const auto* other_transform =
          other->get_component<Engine::Core::TransformComponent>();
      if (other_unit == nullptr || other_transform == nullptr ||
          other_unit->health <= 0) {
        continue;
      }
      enemy_men += Mission::men_in(*other_unit);
      float x = other_transform->position.x;
      float z = other_transform->position.z;
      // Walk at the nearest man of the company, not its centre.
      if (const auto* formation =
              other->get_component<Engine::Core::FormationPresentationComponent>()) {
        float nearest = 1.0e9F;
        for (const auto& soldier : formation->soldiers) {
          if (!soldier.alive || !soldier.world_motion_valid) {
            continue;
          }
          const float d = std::hypot(soldier.world_x - transform->position.x,
                                     soldier.world_z - transform->position.z);
          if (d < nearest) {
            nearest = d;
            x = soldier.world_x;
            z = soldier.world_z;
          }
        }
      }
      const float d = std::hypot(x - transform->position.x, z - transform->position.z);
      if (d < best) {
        best = d;
        best_x = x;
        best_z = z;
      }
    }
    m_fight.peak_enemy_men = std::max(m_fight.peak_enemy_men, enemy_men);
    m_enemy_men = enemy_men;
    if (enemy_men > m_last_enemy_men) {
      m_arrived += enemy_men - m_last_enemy_men;
    }
    m_last_enemy_men = enemy_men;
    if (!m_opening_done && m_arrived > 0 &&
        (enemy_men * 2 <= m_arrived || unit->health <= 0)) {
      m_opening_done = true;
      std::printf("[commander] opening fight: %d of %d raiders down by %.0fs for %d "
                  "swings and %d of %d health (%d blows taken)\n",
                  m_arrived - enemy_men,
                  m_arrived,
                  m.seconds(),
                  m_fight.swings,
                  unit->max_health - unit->health,
                  unit->max_health,
                  m_fight.contacts_taken);
    }

    auto& input = m_controller.input();
    input.forward = false;
    input.run = false;
    m_since_swing += dt;
    if (best < 70.0F) {
      m_controller.set_view_yaw(
          std::atan2(best_x - transform->position.x, best_z - transform->position.z) *
          57.29577951F);
      input.forward = best > 1.3F;
      input.run = best > 7.0F;
      // Walked into a tree or a cart: step round it, as a player would.
      if (best < m_closest - 0.2F || best < 1.4F) {
        m_closest = best;
        m_not_closing = 0.0F;
      } else {
        m_not_closing += dt;
      }
      if (m_not_closing > 0.8F) {
        input.right = true;
        if (m_not_closing > 2.0F) {
          m_not_closing = 0.0F;
          m_closest = best;
        }
      } else {
        input.right = false;
      }
      if (best < 2.6F) {
        m_fight.fighting_seconds += dt;
        if (m_since_swing >= 0.45F) {
          m_since_swing = 0.0F;
          ++m_fight.swings;
          m_controller.primary_action_down();
          m_controller.primary_action_up();
        }
      }
    }
    (void)m_controller.update_simulation(world, id, Playthrough::k_local_owner, dt);
    // Marcellus carries a bow by default; this probe measures his sword, and
    // the stance is his to change, so he takes it in hand once.
    if (!m_blade_out) {
      if (const auto* aim =
              entity->get_component<Engine::Core::RpgCommanderAimComponent>();
          aim != nullptr && aim->stance_resolved) {
        m_blade_out = true;
        if (aim->stance == Engine::Core::FpvWeaponStance::Bow) {
          m_controller.toggle_weapon_stance(world, id, Playthrough::k_local_owner);
        }
      }
    }

    if (m.seconds() >= m_next_print) {
      m_next_print += 10.0F;
      std::printf("  [%6.1fs] commander hp %d/%d at (%.1f,%.1f) nearest enemy %.1fm "
                  "enemy men %d (arrived %d) swings %d hits taken %d\n",
                  m.seconds(),
                  unit->health,
                  unit->max_health,
                  transform->position.x,
                  transform->position.z,
                  best,
                  enemy_men,
                  m_arrived,
                  m_fight.swings,
                  m_fight.contacts_taken);
    }
  }

  [[nodiscard]] auto fight() const -> CommanderFight { return m_fight; }
  [[nodiscard]] auto arrived() const -> int { return m_arrived; }
  [[nodiscard]] auto enemy_men() const -> int { return m_enemy_men; }

private:
  bool m_started = false;
  bool m_blade_out = false;
  bool m_opening_done = false;
  CommanderControlController m_controller;
  CommanderFight m_fight;
  float m_since_swing = 0.0F;
  float m_closest = 1.0e9F;
  float m_not_closing = 0.0F;
  float m_next_print = 0.0F;
  int m_last_enemy_men = 0;
  int m_arrived = 0;
  int m_enemy_men = 0;
};

class CommanderPowerTest : public BattlefieldConductTest {
protected:
  static void fight(const char* label) {
    Mission mission;
    ASSERT_TRUE(mission.load_file(QString::fromLatin1(k_mission_file)))
        << mission.error().toStdString();
    CommanderPlayer player;
    ConductMonitor monitor;
    mission.set_step_observer([&player, &monitor](Mission& m, float dt) {
      player.observe(m, dt);
      monitor.observe(m, dt);
    });
    const auto report = mission.run({}, 300.0F);
    monitor.finish(mission);
    monitor.print(label);
    const auto fight = player.fight();
    const int killed = player.arrived() - player.enemy_men();
    std::printf("[commander] %s %s\n", label, report.line().c_str());
    std::printf("[commander] %s enemy men arrived=%d killed=%d fighting=%.0fs "
                "(%.1f kills/min in contact) swings=%d hp=%d/%d hits_taken=%d "
                "died_at=%.0fs\n",
                label,
                player.arrived(),
                killed,
                fight.fighting_seconds,
                fight.fighting_seconds > 1.0F
                    ? static_cast<float>(killed) * 60.0F / fight.fighting_seconds
                    : 0.0F,
                fight.swings,
                fight.health_end,
                fight.health_max,
                fight.contacts_taken,
                fight.died_at);
  }
};

TEST_F(CommanderPowerTest, CommanderFightsAheadOfHisEscort) {
  fight("commander");
}

// Soldier by soldier, not only company by company: a man marching in step
// keeps his heading, and nobody in the company spends his time stepping back
// the way he came. Both ran several times higher while slots teleported
// sideways, companies wheeled in jerks and stragglers paced between two
// waypoints; the limits sit well above what the mission measures now.
void expect_steady_soldiers(const Totals& totals) {
  const float marching_minutes = std::max(1.0F, totals.seconds_by_state[1] / 60.0F);
  EXPECT_LT(static_cast<float>(totals.flips_by_state[1]) / marching_minutes, 60.0F)
      << "soldiers on the march flip their heading";
  const float minutes = std::max(1.0F, totals.soldier_seconds / 60.0F);
  EXPECT_LT(static_cast<float>(totals.soldier_step_reversals) / minutes, 30.0F)
      << "soldiers step back and forth";
}

TEST_F(BattlefieldConductTest, EscortLeftToItself) {
  const auto totals = play("escort", {}, 300.0F);
  EXPECT_EQ(totals.vanished_alive, 0) << "a living unit left the world";
  EXPECT_EQ(totals.stuck_incidents, 0) << "a unit stood on an active order";
  EXPECT_EQ(totals.stranded_incidents, 0) << "a soldier was left out of his company";
  EXPECT_EQ(totals.spawned_in_sight, 0) << "a wave appeared in the player's sight";
  expect_steady_soldiers(totals);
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
  EXPECT_EQ(totals.stranded_incidents, 0) << "a soldier was left out of his company";
  EXPECT_EQ(totals.spawned_in_sight, 0) << "a wave appeared in the player's sight";
  expect_steady_soldiers(totals);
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
  EXPECT_EQ(totals.stranded_incidents, 0) << "a soldier was left out of his company";
  expect_steady_soldiers(totals);
}

} // namespace
