#include "game/commander/commander_traversal.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "game/audio/cue_ids.h"
#include "game/core/commander_flight.h"
#include "game/core/commander_ride.h"
#include "game/core/component.h"
#include "game/core/fighter_cue.h"
#include "game/core/scrambler.h"
#include "game/core/world.h"
#include "game/systems/movement/body_profile.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/rigid_bodies.h"

namespace Game::Commander::Traversal {
namespace {

namespace Ground = Game::Systems::LedGround;
using Animation::TraversalMove;
using Game::Systems::GateService;

constexpr float k_reach = 0.64F;
constexpr float k_reach_in_the_air = 0.34F;
constexpr float k_probe = 0.10F;
// He goes for a face he heads at, not for one he runs along.
constexpr float k_squarest = 0.45F;
// Heights this close to each other are one top.
constexpr float k_level = 0.10F;
// This far past the start of a thing he stands on it.
constexpr float k_onto_it = 0.02F;

auto clear_crossing(Engine::Core::World& world, const Climb& climb) -> bool {
  if (GateService::blocks_line(climb.from, climb.to) ||
      GateService::blocks_move(climb.from, climb.to)) {
    return false;
  }
  // From a leap on it is the last step to the face that counts. He goes over the
  // edge at its own height, and on up with whatever rises behind it.
  auto start = climb.lip - (climb.inward() * std::min(climb.distance(), k_reach));
  auto end = climb.to;
  start.setY(climb.lip.y());
  end.setY(std::max(climb.lip.y(), climb.to.y()));
  if (Game::Systems::first_rigid_body_intersection_fraction(
          &world, start, end, Ground::k_body_radius) < 1.0F) {
    return false;
  }
  int const steps = static_cast<int>(std::ceil((end - start).length() / k_probe));
  auto previous = start;
  for (int i = 1; i <= steps; ++i) {
    auto const at = start + (end - start) * (static_cast<float>(i) / steps);
    auto const hit = Ground::contact(at.x(), at.z(), Ground::k_body_radius, at.y());
    if (hit.depth > 0.0F || hit.support > at.y() + Ground::k_step_height ||
        !Ground::clears_buildings(previous, at, Ground::k_body_radius, at.y(), 0.0F)) {
      return false;
    }
    previous = at;
  }
  return true;
}

struct Face {
  // How far off it is, square to it.
  float distance{0.0F};
  QVector3D into;
};

// The first face in his way, and the way straight into it: the way it stops
// him harder.
auto face_ahead(const QVector3D& from,
                const QVector3D& direction,
                float reach) -> std::optional<Face> {
  constexpr float k_look = 0.05F;
  auto const depth_at = [&](float x, float z) {
    return Ground::contact(x, z, Ground::k_body_radius, from.y()).depth;
  };
  for (float along = 0.0F; along <= reach; along += k_look) {
    auto const at = from + direction * along;
    float const depth = depth_at(at.x(), at.z());
    if (depth > 0.0F) {
      QVector3D const harder(
          depth_at(at.x() + k_look, at.z()) - depth_at(at.x() - k_look, at.z()),
          0.0F,
          depth_at(at.x(), at.z() + k_look) - depth_at(at.x(), at.z() - k_look));
      auto const into = harder.isNull() ? direction : harder.normalized();
      return Face{along * QVector3D::dotProduct(direction, into) +
                      Ground::k_body_radius - depth,
                  into};
    }
    // An arcade has only its eave to take hold of.
    if (Ground::under_roof(at.x(), at.z(), from.y())) {
      return Face{along, direction};
    }
  }
  return std::nullopt;
}

// Something low and narrow with clear ground behind it, not a parapet over a drop.
// He keeps going the way he was, whatever way it lies. His hands go down on its
// highest part, so that has to be near him.
auto vault_over(const CommanderHandles& body,
                const QVector3D& from,
                const QVector3D& direction,
                float near) -> std::optional<Climb> {
  constexpr float k_deepest = 0.60F;
  float const at_hand = near + (2.0F * Ground::k_body_radius) + k_probe;
  std::optional<QVector3D> top;
  std::optional<QVector3D> clear;
  float end = Climb::k_max_span;
  for (float along = k_probe; along <= end; along += k_probe) {
    auto at = from + direction * along;
    auto const height = Ground::ledge_height(
        at.x(), at.z(), Ground::k_body_radius, from.y(), Climb::k_vault_height);
    if (!height) {
      break;
    }
    // A slot before it he sails over. Behind it there has to be ground.
    if (*height < from.y() - k_deepest) {
      if (top) {
        break;
      }
      continue;
    }
    at.setY(*height);
    if (*height > from.y() + Ground::k_step_height) {
      if (!top || *height > top->y() + k_level) {
        if (along > at_hand) {
          break;
        }
        top = at;
      }
      continue;
    }
    auto const footing =
        top ? footing_at(body.entity, at, from.y(), Ground::k_step_height)
            : std::nullopt;
    if (!footing) {
      continue;
    }
    if (!clear) {
      // On clear ground he comes down where the swing takes him.
      float const landing =
          QVector3D::dotProduct(*top - from, direction) +
          Engine::Core::climb_reach(TraversalMove::Vault, body.transform.scale.y);
      end = std::min(end, std::max(along, landing));
    }
    clear = footing;
  }
  if (!clear) {
    return std::nullopt;
  }
  return Climb{.from = from, .lip = *top, .into = direction, .to = *clear};
}

// A parapet stands above the deck it guards: the first spot behind it where he
// can let himself down.
auto behind_a_parapet(const CommanderHandles& body,
                      const QVector3D& lip,
                      const QVector3D& into) -> std::optional<QVector3D> {
  constexpr float k_parapet = 1.0F;
  // The crest of a town wall.
  constexpr float k_thickest = 1.20F;
  for (float in = k_probe; in <= k_thickest; in += k_probe) {
    auto const at = lip + into * in;
    auto const floor =
        Ground::ledge_height(at.x(), at.z(), Ground::k_body_radius, lip.y(), 0.0F);
    if (!floor || *floor < lip.y() - k_parapet) {
      return std::nullopt;
    }
    if (*floor > lip.y() - Ground::k_step_height) {
      continue;
    }
    auto const clear_of_it =
        footing_at(body.entity, at + into * Ground::k_body_radius, *floor, 0.0F);
    return clear_of_it && std::abs(clear_of_it->y() - *floor) < 0.01F ? clear_of_it
                                                                      : std::nullopt;
  }
  return std::nullopt;
}

// A rock or a hillside leans back: its foot is nearer to him than its edge.
auto lean_of_the_face(const Climb& climb, float foot) -> QVector3D {
  auto const inward = climb.inward();
  float const run =
      std::max(0.0F, QVector3D::dotProduct(climb.lip - climb.from, inward) - foot);
  float const rise = std::max(climb.lip.y() - climb.from.y(), 0.1F);
  return (inward * rise - QVector3D(0.0F, run, 0.0F)).normalized();
}

// The way up from one spot at the foot of a face.
auto way_up(const CommanderHandles& body,
            const QVector3D& from,
            const QVector3D& direction,
            float near) -> std::optional<Climb> {
  // Nothing is climbed from under a roof. From the street, the columns of an
  // arcade are a face like any other, with the roof for its ledge.
  if (Ground::under_roof(from.x(), from.z(), from.y())) {
    return std::nullopt;
  }
  auto const ahead = from + direction * near;
  bool const scramble = Ground::slope_at(ahead.x(), ahead.z()).too_steep;
  if (!scramble &&
      Ground::contact(ahead.x(), ahead.z(), Ground::k_body_radius, from.y()).depth <=
          0.0F &&
      !Ground::under_roof(ahead.x(), ahead.z(), from.y())) {
    return std::nullopt;
  }
  if (!scramble) {
    if (auto const vault = vault_over(body, from, direction, near)) {
      return vault;
    }
  }
  float const scale = body.transform.scale.y;
  float const step_in = Engine::Core::climb_reach(TraversalMove::Mantle, scale);
  // On a hillside he stands at the face already, as far off as he climbs it.
  float const hangs_off = -Engine::Core::climb_reach(TraversalMove::Climb, scale);
  auto const face = scramble ? std::optional(Face{hangs_off, direction})
                             : face_ahead(from, direction, near);
  if (!face || QVector3D::dotProduct(direction, face->into) < k_squarest) {
    return std::nullopt;
  }
  Climb climb{.from = from, .into = face->into};
  float const foot = face->distance + k_onto_it;
  auto const edge = from + face->into * foot;
  std::optional<QVector3D> top;
  for (float in = 0.0F; foot + in <= Climb::k_max_span; in += k_probe) {
    auto at = edge + face->into * in;
    auto const height = Ground::ledge_height(
        at.x(), at.z(), Ground::k_body_radius, from.y(), Climb::k_max_climb);
    if (!height) {
      return std::nullopt;
    }
    float const rise = *height - from.y();
    if (rise <= Ground::k_step_height) {
      continue;
    }
    // An edge stands over its foot. What rises farther off is not what stops him.
    if (!top && in > rise) {
      return std::nullopt;
    }
    at.setY(*height);
    // A rock goes on rising behind its edge, but no longer stops him there.
    if (!top &&
        (scramble ||
         Ground::contact(edge.x(), edge.z(), Ground::k_body_radius, *height).depth <=
             0.0F)) {
      top = at;
    }
    auto const footing =
        top ? footing_at(body.entity, at, from.y(), Climb::k_max_climb) : std::nullopt;
    if (!footing) {
      continue;
    }
    climb.lip = *top;
    climb.to = *footing;
    break;
  }
  if (climb.to.isNull()) {
    return std::nullopt;
  }
  if (scramble) {
    climb.lip = climb.to - face->into * step_in;
    climb.lip.setY(climb.to.y());
    climb.into = lean_of_the_face(climb, foot);
    return climb;
  }
  if (auto const deck = behind_a_parapet(body, climb.lip, climb.into)) {
    climb.to = *deck;
    return climb;
  }
  // Where the pull-up leaves him, if there is room for him there.
  auto const inside = footing_at(
      body.entity, climb.lip + climb.into * step_in, from.y(), Climb::k_max_climb);
  if (inside && std::abs(inside->y() - climb.lip.y()) <= Ground::k_step_height) {
    climb.to = *inside;
  }
  climb.into = lean_of_the_face(climb, foot);
  return climb;
}

// True where something besides the face is in his way up to its edge: it hangs over
// him, or stands out of the wall beside him.
auto is_barred(const CommanderHandles& body, Climb climb) -> bool {
  // His shoulder may brush it as he goes by.
  constexpr float k_brush = 0.08F;
  constexpr float k_look = 0.06F;
  constexpr float k_shoulders = Ground::k_body_radius - k_brush;
  auto const off_the_face = climb.inward() * Ground::k_body_radius;
  auto now = Engine::Core::climb_moment(climb, body.transform.scale.y);
  while (now.can_let_go()) {
    auto const& feet = now.feet;
    auto const behind = feet - off_the_face;
    if (Ground::hung_over(feet.x(),
                          feet.z(),
                          k_shoulders,
                          feet.y() + k_brush,
                          feet.y() + Ground::k_body_height - k_brush) ||
        Ground::contact(behind.x(), behind.z(), k_shoulders, feet.y()).depth > 0.0F) {
      return true;
    }
    climb.elapsed += k_look;
    now = Engine::Core::climb_moment(climb, body.transform.scale.y);
  }
  return false;
}

// He goes up where the wall is clear: right before him, or else at the nearest spot to
// either side of an awning, a bay or a corner. `way_up_from` finds the way up from one
// spot, into the face the way it is told.
template <typename WayUpFrom>
auto clear_way_up(const CommanderHandles& body,
                  const QVector3D& from,
                  const QVector3D& direction,
                  WayUpFrom&& way_up_from) -> std::optional<Climb> {
  constexpr std::array k_aside{
      0.35F, -0.35F, 0.70F, -0.70F, 1.05F, -1.05F, 1.40F, -1.40F};
  std::optional<Climb> const straight = way_up_from(from, direction);
  if (!straight || straight->is_vault() || !is_barred(body, *straight)) {
    return straight;
  }
  auto const into = straight->inward();
  QVector3D const along(into.z(), 0.0F, -into.x());
  for (float const aside : k_aside) {
    std::optional<Climb> beside = way_up_from(from + along * aside, into);
    if (!beside) {
      continue;
    }
    beside->from = from;
    if (!is_barred(body, *beside)) {
      return beside;
    }
  }
  return std::nullopt;
}

auto hold_from(Engine::Core::World& world,
               const CommanderHandles& body,
               const QVector3D& from,
               const QVector3D& direction,
               float near) -> std::optional<Climb> {
  auto const onto_a_ledge = [&](const QVector3D& spot, const QVector3D& way) {
    auto const hold = way_up(body, spot, way, near);
    return hold && clear_crossing(world, *hold) ? hold : std::nullopt;
  };
  return clear_way_up(body, from, direction, onto_a_ledge);
}

// Every hand and foot is heard as it takes its place on the stone.
void sound_the_holds(const Engine::Core::Entity& entity,
                     const Engine::Core::ClimbMoment& before,
                     const Engine::Core::ClimbMoment& now) {
  bool const goes_round = before.phase > now.phase;
  float const last =
      before.move == now.move ? before.phase - (goes_round ? 1.0F : 0.0F) : -1.0F;
  bool hand = false;
  bool foot = false;
  for (auto const& hold : Animation::traversal_holds(now.move)) {
    bool const taken =
        hold.from > last && hold.from <= now.phase && hold.to > now.phase;
    bool const by_hand = hold.limb == Animation::TraversalLimb::HandL ||
                         hold.limb == Animation::TraversalLimb::HandR;
    hand |= taken && by_hand;
    foot |= taken && !by_hand;
  }
  if (hand) {
    publish_cue(entity, Game::Audio::Cue::k_move_grip);
  }
  if (foot) {
    publish_cue(entity, Game::Audio::Cue::k_move_footstep_hard);
  }
}

} // namespace

auto footing_at(const Engine::Core::Entity& man,
                const QVector3D& at,
                float feet,
                float reach) -> std::optional<QVector3D> {
  auto const height =
      Ground::ledge_height(at.x(), at.z(), Ground::k_body_radius, feet, reach);
  if (!height || Ground::slope_at(at.x(), at.z()).too_steep) {
    return std::nullopt;
  }
  auto profile = Game::Systems::motor_profile_for(man);
  // The destination is for the man on foot, including when dismounting.
  profile.radius = Ground::k_body_radius;
  profile.rider_lift = 0.0F;
  profile.feet = *height;
  QVector3D const spot(at.x(), *height, at.z());
  return Game::Systems::Walkability::can_stand(spot, profile) ? std::optional(spot)
                                                              : std::nullopt;
}

auto feet_of(const CommanderHandles& body) -> QVector3D {
  auto const& p = body.transform.position;
  return {p.x, feet_height(body.commander_data, body.transform), p.z};
}

auto find_hold(Engine::Core::World& world,
               const CommanderHandles& body,
               const QVector3D& direction) -> std::optional<Climb> {
  auto const id = body.entity.get_id();
  auto const* data = body.commander_data;
  if ((data != nullptr && data->dive_attack_active) ||
      direction.lengthSquared() < 0.01F ||
      world.has<Engine::Core::RaftRiderComponent>(id)) {
    return std::nullopt;
  }
  // The hands find the same holds from a jump as from the street. A face met in
  // the air is climbed from wherever the feet are when it is caught.
  return hold_from(world,
                   body,
                   feet_of(body),
                   direction.normalized(),
                   data != nullptr && data->jump_active ? k_reach_in_the_air : k_reach);
}

auto find_across(Engine::Core::World& world,
                 const CommanderHandles& body,
                 const QVector3D& direction,
                 float reach) -> std::optional<Climb> {
  constexpr float k_clear_of_this_one = 0.70F;
  auto const from = feet_of(body);
  auto const way = direction.normalized();
  for (float along = k_clear_of_this_one; along <= reach; along += k_probe) {
    auto const at = from + way * along;
    if (GateService::blocks_line(from, at)) {
      return std::nullopt;
    }
    if (Ground::contact(at.x(), at.z(), Ground::k_body_radius, from.y()).depth <=
        0.0F) {
      continue;
    }
    auto hold = hold_from(world, body, at - way * k_reach_in_the_air, way, k_reach);
    if (!hold || hold->is_vault() ||
        Game::Systems::first_rigid_body_intersection_fraction(
            &world, from, at, Ground::k_body_radius) < 1.0F) {
      return std::nullopt;
    }
    hold->from = from;
    return hold;
  }
  return std::nullopt;
}

auto moment_of(const CommanderHandles& body,
               const Climb& climb) -> Engine::Core::ClimbMoment {
  return Engine::Core::climb_moment(climb, body.transform.scale.y);
}

auto still_there(const CommanderHandles& body, const Climb& climb) -> bool {
  if (GateService::blocks_line(climb.from, climb.to)) {
    return false;
  }
  auto const& registry = *body.entity.registry();
  if (auto const* ride = registry.try_get<Engine::Core::CommanderRideComponent>(
          body.entity.get_id())) {
    return Engine::Core::mount_at(registry, ride->mount).has_value();
  }
  auto const& p = climb.to;
  auto const hit = Ground::contact(p.x(), p.z(), Ground::k_body_radius, p.y());
  return hit.depth <= 0.0F && std::abs(hit.support - p.y()) < 0.05F;
}

auto advance(const CommanderHandles& body, Climb& climb, float dt) -> bool {
  auto* data = body.commander_data;
  auto* registry = body.entity.registry();
  auto const id = body.entity.get_id();
  bool const takes_hold = climb.elapsed <= 0.0F;
  auto const before = takes_hold ? Engine::Core::ClimbMoment{} : moment_of(body, climb);
  climb.elapsed += dt;
  auto const now = moment_of(body, climb);
  sound_the_holds(body.entity, before, now);
  bool const goes_on = now.seconds_left > 0.5F * dt;
  auto const feet = goes_on ? now.feet : climb.to;
  float const ground = Ground::surface_height(feet.x(), feet.z());
  float const height = std::max(0.0F, feet.y() - ground);
  body.transform.position = {feet.x(), ground, feet.z()};
  if (data != nullptr) {
    data->jump_height_offset = height;
  } else {
    // Only a commander is drawn above the place where he stands.
    body.transform.position.y += height;
    if (auto* scrambler = registry->try_get<Engine::Core::ScramblerComponent>(id)) {
      scrambler->height = height;
    }
  }
  if (goes_on) {
    return true;
  }
  if (data != nullptr) {
    data->jump_active = false;
    data->airborne_velocity = 0.0F;
  }
  if (now.move == TraversalMove::Hop) {
    // Down behind the parapet.
    if (data != nullptr) {
      float const speed =
          -Engine::Core::climb_velocity(climb, body.transform.scale.y).y();
      data->landing_left = landing_seconds(speed);
    }
    publish_cue(body.entity, Game::Audio::Cue::k_combat_land);
  }
  registry->remove<Climb>(id);
  return false;
}

} // namespace Game::Commander::Traversal
