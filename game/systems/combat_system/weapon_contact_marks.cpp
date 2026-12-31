#include "weapon_contact_marks.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "../../core/commander_flight.h"
#include "../../core/commander_ride.h"
#include "../../core/component_gameplay.h"
#include "../../core/height_over_ground.h"
#include "../../core/struck_matter.h"
#include "../../core/world.h"
#include "../../units/spawn_type.h"
#include "../formation_combat_geometry.h"
#include "../rpg_combat_system/body_wounds.h"
#include "../rpg_combat_system/rpg_targeting.h"
#include "damage_application.h"
#include "target_rules.h"

namespace Game::Systems::Combat {

namespace {

using Shown = Engine::Core::RpgContactPresentationComponent;
using Engine::Core::RpgContactOutcome;
using Engine::Core::StruckMatter;

// Where a contact is seen on somebody.
struct Place {
  QVector3D point;
  // Level, from the middle of the body out through the point.
  QVector3D off_the_body;
  // What his feet are on, and how large he is drawn next to the authored figure.
  float floor{0.0F};
  float scale{1.0F};
  // On his own feet and nobody's file: the point is a point on his body.
  bool stands_alone{false};
};

[[nodiscard]] auto place_on_body(const Engine::Core::Entity& struck,
                                 const WeaponContact& contact) -> Place {
  Place place{
      .point = contact.point,
      .off_the_body =
          QVector3D(-contact.travel.x(), 0.0F, -contact.travel.z()).normalized()};
  auto const* body = struck.get_component<Engine::Core::TransformComponent>();
  if (body == nullptr) {
    return place;
  }
  place.scale = std::max(0.05F, body->scale.y);
  place.floor = Game::Commander::feet_height(
      struck.get_component<Engine::Core::CommanderComponent>(), *body);
  if (place.point.isNull()) {
    place.point = {body->position.x,
                   place.floor + (place.scale * RpgCombat::k_hurt_body_chest_height),
                   body->position.z};
    return place;
  }
  place.stands_alone = !Engine::Core::is_on_horseback(struck) &&
                       !Engine::Core::mount_under(struck) &&
                       !FormationCombat::has_formation_slots(struck);
  if (!place.stands_alone) {
    return place;
  }
  // A traced weapon can be higher than its victim during an overhand cut. Only a lone
  // foot soldier has the unit origin as a reliable floor.
  place.point.setY(std::clamp(place.point.y(),
                              place.floor + (0.35F * place.scale),
                              place.floor + (1.55F * place.scale)));
  QVector3D const out(
      place.point.x() - body->position.x, 0.0F, place.point.z() - body->position.z);
  if (out.length() > 0.02F) {
    place.off_the_body = out.normalized();
  }
  return place;
}

// What a weapon strikes loose goes on with it, off the body and never through it.
[[nodiscard]] auto way_struck_loose(const QVector3D& travel,
                                    const QVector3D& off_the_body) -> QVector3D {
  constexpr float k_with_the_weapon = 0.85F;
  constexpr float k_off_the_body = 0.55F;
  constexpr float k_up = 0.22F;
  float const into = std::min(0.0F, QVector3D::dotProduct(travel, off_the_body));
  return ((travel - (off_the_body * into)) * k_with_the_weapon +
          off_the_body * k_off_the_body + QVector3D(0.0F, k_up, 0.0F))
      .normalized();
}

[[nodiscard]] auto seconds_in_sight(RpgContactOutcome outcome, bool personal) -> float {
  constexpr float k_glancing = 0.16F;
  constexpr float k_ringing = 0.24F;
  // Chips and splinters have to come down again.
  constexpr float k_wounding = 0.42F;
  constexpr float k_personal_wounding = 0.85F;
  switch (outcome) {
  case RpgContactOutcome::Dodge:
    return k_glancing;
  case RpgContactOutcome::Damage:
    return personal ? k_personal_wounding : k_wounding;
  default:
    return k_ringing;
  }
}

void mark_cut(Engine::Core::Entity& struck,
              const Place& place,
              const QVector3D& travel) {
  constexpr float k_degrees = 180.0F / std::numbers::pi_v<float>;
  auto const* body = struck.get_component<Engine::Core::TransformComponent>();
  auto* marks =
      Engine::Core::get_or_add_component<Engine::Core::CutMarksPresentationComponent>(
          &struck);
  if (body == nullptr || marks == nullptr) {
    return;
  }
  // The way round him to his right, and up him, is the skin the edge ran along.
  QVector3D const round_him(place.off_the_body.z(), 0.0F, -place.off_the_body.x());
  float const round = QVector3D::dotProduct(travel, round_him);
  marks->add({.bearing_degrees = RpgCombat::blow_bearing_degrees(
                  *body, place.point.x(), place.point.z()),
              .height = (place.point.y() - place.floor) / place.scale,
              .slant_degrees = std::atan2(travel.y(), round) * k_degrees,
              .drawn = std::min(1.0F, std::hypot(round, travel.y()))});
}

} // namespace

void show_weapon_contact(Engine::Core::World& world,
                         Engine::Core::Entity& struck,
                         const WeaponContact& contact) {
  auto* shown = Engine::Core::get_or_add_component<Shown>(&struck);
  if (shown == nullptr) {
    return;
  }
  auto const place = place_on_body(struck, contact);
  auto const way = way_struck_loose(contact.travel, place.off_the_body);
  auto const matter = Engine::Core::matter_of(*struck.registry(), struck.get_id());
  shown->add({.x = place.point.x(),
              .y = place.point.y(),
              .z = place.point.z(),
              .way_x = way.x(),
              .way_y = way.y(),
              .way_z = way.z(),
              .height = place.point.y() - place.floor,
              .lifetime = seconds_in_sight(contact.outcome, contact.personal),
              .intensity = std::max(0.1F, contact.intensity),
              .outcome = contact.outcome,
              .matter = matter});
  if (!contact.personal || !place.stands_alone || matter != StruckMatter::Flesh ||
      contact.outcome != RpgContactOutcome::Damage) {
    return;
  }
  mark_cut(struck, place, contact.travel);
}

} // namespace Game::Systems::Combat
