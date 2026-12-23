#include "game/commander/commander_traversal.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/audio/cue_ids.h"
#include "game/commander/commander_wall_deck.h"
#include "game/core/commander_flight.h"
#include "game/core/component.h"
#include "game/core/wall_walk_geometry.h"
#include "game/core/world.h"
#include "game/systems/movement/body_profile.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/rigid_bodies.h"

namespace Game::Commander::Traversal {
namespace {

namespace Ground = Game::Systems::LedGround;
namespace Wall = Game::Systems::WallWalk;
using Engine::Core::WallWalkerComponent;
using Game::Systems::GateService;

constexpr float k_reach = 0.64F;
constexpr float k_probe = 0.10F;

auto clear_crossing(Engine::Core::World& world, const Climb& climb) -> bool {
  if (GateService::blocks_line(climb.from, climb.to) ||
      GateService::blocks_move(climb.from, climb.to)) {
    return false;
  }
  auto start = climb.from;
  auto end = climb.to;
  start.setY(climb.crest);
  end.setY(climb.crest);
  if (Game::Systems::first_rigid_body_intersection_fraction(
          &world, start, end, Ground::k_body_radius) < 1.0F) {
    return false;
  }
  int const steps = static_cast<int>(std::ceil((end - start).length() / k_probe));
  for (int i = 1; i <= steps; ++i) {
    auto const at = start + (end - start) * (static_cast<float>(i) / steps);
    auto const hit = Ground::contact(
        at.x(), at.z(), Ground::k_body_radius, climb.crest, climb.wall_id);
    if (hit.depth > 0.0F || hit.support > climb.crest + Ground::k_step_height) {
      return false;
    }
  }
  return true;
}

// The same wall lane takes over whether reached by a stair, ladder or climb.
// Aim through the face, so running alongside a wall never drags the player up.
auto wall_hold(Engine::Core::World& world,
               const CommanderHandles& body,
               const QVector3D& from,
               const QVector3D& direction,
               float reach) -> std::optional<Climb> {
  auto const nodes =
      WallDeck::gather(world, body.unit.owner_id, from.x(), from.z(), 3.0F);
  std::optional<Climb> best;
  float nearest = Climb::k_max_span;
  for (auto const& node : nodes) {
    auto const normal = QVector3D(node.inner_x, 0.0F, node.inner_z).normalized();
    float const toward = QVector3D::dotProduct(direction, normal);
    if (std::abs(toward) < 0.65F) {
      continue;
    }
    QVector3D const center(node.x, 0.0F, node.z);
    float const across = QVector3D::dotProduct(from - center, normal);
    // Hard against the inner face he is already under the walk: the hands
    // take its edge and the feet come up onto it behind him.
    float const distance = (Wall::k_deck_lane - across) / toward;
    if (distance < -Wall::k_deck_lane || distance > nearest ||
        (best && distance == nearest && node.id > best->wall_id)) {
      continue;
    }
    auto target = from + direction * distance;
    auto const deck = WallDeck::surface_at(nodes, target.x(), target.z());
    if (!deck || deck->node_id != node.id || deck->on_access) {
      continue;
    }
    float const base = Ground::surface_height(target.x(), target.z());
    target.setY(base + deck->elevation);
    float const crest = base + (toward > 0.0F ? Wall::k_crest_height : deck->elevation);
    if (crest - from.y() > reach || crest <= from.y() + Ground::k_step_height) {
      continue;
    }
    Climb const plan{.from = from, .to = target, .crest = crest, .wall_id = node.id};
    if (clear_crossing(world, plan)) {
      nearest = distance;
      best = plan;
    }
  }
  return best;
}

auto surface_hold(const CommanderHandles& body,
                  const QVector3D& from,
                  const QVector3D& direction,
                  float reach) -> std::optional<Climb> {
  // Start close enough to touch the face. Stop at the first shelf that can
  // take the body. A narrow, low obstacle can be cleared in one vault.
  auto const near =
      from + direction * (body.commander_data->jump_active ? 0.34F : k_reach);
  // Nothing is climbed from under a roof. From the street, the columns of an
  // arcade are a face like any other, with the roof for its ledge.
  if (Ground::under_roof(from.x(), from.z(), from.y())) {
    return std::nullopt;
  }
  bool const scramble = Ground::slope_at(near.x(), near.z()).too_steep;
  if (!scramble &&
      Ground::contact(near.x(), near.z(), Ground::k_body_radius, from.y()).depth <=
          0.0F &&
      !Ground::under_roof(near.x(), near.z(), from.y())) {
    return std::nullopt;
  }
  auto profile = Game::Systems::motor_profile_for(body.entity);
  std::optional<Climb> shelf;
  // A run can meet the obstacle at the outer edge of hand reach. Allow
  // the full crossing span when looking for clear ground past its far side.
  constexpr int steps = static_cast<int>(Climb::k_max_span / k_probe);
  for (int i = 1; i <= steps; ++i) {
    auto p = from + direction * (k_probe * static_cast<float>(i));
    auto const height =
        Ground::ledge_height(p.x(), p.z(), Ground::k_body_radius, from.y(), reach);
    if (!height) {
      break;
    }
    if (!shelf && *height <= from.y() + Ground::k_step_height) {
      continue;
    }
    p.setY(*height);
    profile.feet = *height;
    if (Ground::slope_at(p.x(), p.z()).too_steep ||
        !Game::Systems::Walkability::can_stand(p, profile)) {
      continue;
    }
    // Keep a landing on top of wide cover unless we find clear ground
    // beyond it. A rounded boulder should not count as a through vault.
    if (!shelf || *height > shelf->crest) {
      shelf = Climb{.from = from, .to = p, .crest = *height};
      if (scramble) {
        break;
      }
      if (*height - from.y() > Climb::k_vault_height) {
        // A parapet stands above the deck it guards. Swing the feet over it
        // and set them down on the deck, clear of the merlons.
        constexpr float k_parapet = 1.0F;
        for (int j = i + 1; j <= steps; ++j) {
          auto deck = from + direction * (k_probe * static_cast<float>(j));
          auto const floor = Ground::ledge_height(
              deck.x(), deck.z(), Ground::k_body_radius, shelf->crest, 0.0F);
          if (!floor || *floor < shelf->crest - k_parapet) {
            break;
          }
          if (*floor > shelf->crest - Ground::k_step_height) {
            continue;
          }
          deck += direction * Ground::k_body_radius;
          auto const settled = Ground::ledge_height(
              deck.x(), deck.z(), Ground::k_body_radius, *floor, 0.0F);
          deck.setY(*floor);
          profile.feet = *floor;
          if (settled && std::abs(*settled - *floor) < 0.01F &&
              Game::Systems::Walkability::can_stand(deck, profile)) {
            shelf->to = deck;
          }
          break;
        }
        break;
      }
      continue;
    }
    if (std::abs(*height - Ground::surface_height(p.x(), p.z())) < 0.01F &&
        std::abs(*height - from.y()) <= Ground::k_step_height) {
      shelf->to = p;
      break;
    }
  }
  return shelf;
}

auto wall_standing(const Engine::Core::Registry& registry,
                   Engine::Core::EntityID id) -> bool {
  auto const* unit = registry.try_get<Engine::Core::UnitComponent>(id);
  return unit && unit->health > 0 &&
         registry.has<Engine::Core::WallSegmentComponent>(id) &&
         !registry.has<Engine::Core::PendingRemovalComponent>(id);
}

auto landing_intact(const CommanderHandles& body, const Climb& climb) -> bool {
  if (GateService::blocks_line(climb.from, climb.to)) {
    return false;
  }
  if (climb.wall_id != 0) {
    return wall_standing(*body.entity.registry(), climb.wall_id);
  }
  auto const& p = climb.to;
  auto const hit = Ground::contact(p.x(), p.z(), Ground::k_body_radius, p.y());
  return hit.depth <= 0.0F && std::abs(hit.support - p.y()) < 0.05F;
}

// Launch immediately, slow into the grip and tuck over the crest. The
// vertical speed matches on either side of both joins, including a vault
// with a drop back down to the original level.
auto foot_height(const Climb& climb, const Climb::Timing& time, float t) -> float {
  float const over = t - time.lift;
  if (t < time.leap) {
    float const phase = t / time.leap;
    float const push = time.jumped - time.crest_speed * time.leap;
    return climb.from.y() + phase * (time.jumped + push * (1.0F - phase));
  }
  if (over < 0.0F) {
    // Hand over hand: he gains little while an arm reaches and most of a
    // pull while it hauls, so the body goes up the face in surges.
    constexpr float k_surge = 0.55F;
    constexpr float k_turn = 2.0F * std::numbers::pi_v<float>;
    float const period = Climb::k_pull_rise / Climb::k_climb_speed;
    auto const hauled = [&](float seconds) {
      return seconds +
             k_surge * period / k_turn * (std::cos(k_turn * seconds / period) - 1.0F);
    };
    float const rise = climb.crest - climb.from.y() - time.jumped;
    return climb.from.y() + time.jumped +
           rise * hauled(t - time.leap) / hauled(time.lift - time.leap);
  }
  if (over <= time.across) {
    return climb.crest + time.crest_speed * over * (1.0F - over / time.across);
  }
  float const falling = over - time.across;
  return climb.crest -
         falling * (time.crest_speed + 0.5F * k_commander_fall_gravity_mps2 * falling);
}

// How far the body moves in from where the hold was caught, so that it
// climbs with its chest to the stone and not an arm's length out in the air.
auto cling(const Climb& climb) -> QVector3D {
  constexpr float k_chest_to_face = 0.38F;
  constexpr float k_look = 0.05F;
  QVector3D toward(climb.to.x() - climb.from.x(), 0.0F, climb.to.z() - climb.from.z());
  float const span = toward.length();
  if (climb.is_vault() || span < 0.05F) {
    return {};
  }
  toward /= span;
  int const looks = static_cast<int>(std::min(span, k_reach + 0.2F) / k_look);
  for (int i = 0; i <= looks; ++i) {
    float const along = k_look * static_cast<float>(i);
    auto const at = climb.from + toward * along;
    float const depth =
        Ground::contact(at.x(), at.z(), Ground::k_body_radius, climb.from.y()).depth;
    bool const eave =
        depth <= 0.0F && Ground::under_roof(at.x(), at.z(), climb.from.y());
    if (depth <= 0.0F && !eave) {
      continue;
    }
    float const face = eave ? along : along + Ground::k_body_radius - depth;
    return toward * std::max(0.0F, face - k_chest_to_face);
  }
  return {};
}

} // namespace

void leave_deck(const CommanderHandles& body) {
  auto* registry = body.entity.registry();
  auto const id = body.entity.get_id();
  auto const* walker = registry->try_get<WallWalkerComponent>(id);
  if (walker == nullptr || !walker->player_driven || body.commander_data == nullptr) {
    return;
  }
  body.commander_data->jump_height_offset += walker->elevation;
  registry->remove<WallWalkerComponent>(id);
}

auto deck_elevation(const CommanderHandles& body) -> std::optional<float> {
  auto* registry = body.entity.registry();
  auto const id = body.entity.get_id();
  auto const* walker = registry->try_get<WallWalkerComponent>(id);
  if (!walker || !walker->player_driven) {
    return std::nullopt;
  }
  auto* data = body.commander_data;
  if (!data || !data->fpv_controlled || wall_standing(*registry, walker->wall_id)) {
    return walker->elevation;
  }
  leave_deck(body);
  if (!data->jump_active) {
    begin_flight(*data, 0.0F);
  }
  return std::nullopt;
}

auto find_hold(Engine::Core::World& world,
               const CommanderHandles& body,
               const QVector3D& direction,
               bool running_approach) -> std::optional<Climb> {
  auto const* data = body.commander_data;
  if (!data || !data->fpv_controlled || data->dive_attack_active ||
      direction.lengthSquared() < 0.01F ||
      world.has<Engine::Core::RaftRiderComponent>(body.entity.get_id())) {
    return std::nullopt;
  }
  // From the wall walk the only way further up is a face beside the deck.
  auto const* walker = world.try_get<WallWalkerComponent>(body.entity.get_id());
  if (walker && !walker->player_driven) {
    return std::nullopt;
  }
  auto const& pos = body.transform.position;
  QVector3D const from(pos.x,
                       Ground::surface_height(pos.x, pos.z) +
                           (walker ? walker->elevation : 0.0F) +
                           data->jump_height_offset,
                       pos.z);
  auto const forward = direction.normalized();
  // The hands find the same holds from a jump as from the street. A face
  // met in the air is climbed from wherever the feet are when it is caught.
  float const reach = running_approach ? Climb::k_running_climb : Climb::k_max_climb;
  // A wall with a walk behind its crest is climbed onto the walk. Keep that
  // search out of open strides while Jump is held.
  if (!walker) {
    auto const probe = from + forward * k_reach;
    float const radius = data->jump_active ? Ground::k_body_radius : k_reach;
    if (Ground::contact(probe.x(), probe.z(), radius, from.y()).depth > 0.0F) {
      if (auto const hold = wall_hold(world, body, from, forward, reach)) {
        return hold;
      }
    }
  }
  if (auto const hold = surface_hold(body, from, forward, reach)) {
    return clear_crossing(world, *hold) ? hold : std::nullopt;
  }
  return std::nullopt;
}

auto remaining_seconds(const Climb& climb) -> float {
  return (1.0F - climb.progress) * climb.timing().duration();
}

void advance(const CommanderHandles& body, Climb& climb, bool release, float dt) {
  auto& data = *body.commander_data;
  auto* registry = body.entity.registry();
  auto const id = body.entity.get_id();
  // Once the hands have released the lip the body is already crossing it.
  // Dropping straight down there could put the feet inside a parapet.
  if ((release && climb.can_release()) || !landing_intact(body, climb)) {
    registry->remove<Climb>(id);
    begin_flight(data, 0.0F);
    return;
  }
  // Only move across the face once the feet clear its highest point.
  auto const time = climb.timing();
  climb.progress = std::min(1.0F, climb.progress + dt / time.duration());
  float const t = climb.progress * time.duration();
  float const phase = std::clamp((t - time.lift) / time.across, 0.0F, 1.0F);
  float const over = phase * phase * (3.0F - 2.0F * phase);
  // He is drawn in against the face as the hands take his weight.
  constexpr float k_draw_in_seconds = 0.20F;
  float const drawn = std::clamp(t / k_draw_in_seconds, 0.0F, 1.0F);
  auto const start =
      climb.from + cling(climb) * (drawn * drawn * (3.0F - 2.0F * drawn));
  auto const p = start + (climb.to - start) * over;
  float const feet = climb.progress < 1.0F ? foot_height(climb, time, t) : climb.to.y();
  float const ground = Ground::surface_height(p.x(), p.z());
  body.transform.position = {p.x(), ground, p.z()};
  data.jump_height_offset = feet - ground;
  data.jump_phase = over;
  if (climb.progress < 1.0F) {
    return;
  }
  if (climb.wall_id != 0) {
    auto* walker = registry->emplace<WallWalkerComponent>(id);
    walker->player_driven = true;
    walker->wall_id = climb.wall_id;
    walker->elevation = climb.to.y() - ground;
    body.transform.position.y = climb.to.y();
    data.jump_height_offset = 0.0F;
  }
  data.jump_active = false;
  data.jump_phase = 0.0F;
  data.airborne_velocity = 0.0F;
  registry->remove<Climb>(id);
  publish_cue(body.entity, Game::Audio::Cue::k_combat_land);
}

} // namespace Game::Commander::Traversal
