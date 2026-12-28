#include "dark_portal_system.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "core/component_combat.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/entity.h"
#include "core/world.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/navigation/walkability.h"
#include "units/spawn_type.h"

namespace Game::Systems {

namespace {

using Engine::Core::DarkPortalComponent;
using Engine::Core::EntityID;
using Engine::Core::MovementComponent;
using Engine::Core::PortalArrivalComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;

constexpr float k_gate_half_width = 3.0F;
// How much of a gate's width the ranks take up.
constexpr float k_clear_share = 0.84F;
constexpr float k_gap_between_gates = 1.4F;
constexpr float k_gap_between_companies = 1.2F;
constexpr float k_march_speed = 2.4F;
// The front rank waits for the gate to stand wide enough to walk through.
constexpr float k_first_step = DarkPortalComponent::k_opening_seconds * 0.7F;
constexpr float k_sill_search = 9.0F;

// A dragon folds its wings and still needs a gate of its own.
constexpr float k_flyer_half_width = 4.6F;
constexpr float k_flyer_half_depth = 4.5F;

struct Gate {
  float half_width{k_gate_half_width};
  std::vector<EntityID> companies;
};

[[nodiscard]] auto heading_of(float yaw_degrees) -> QVector3D {
  float const yaw = yaw_degrees * std::numbers::pi_v<float> / 180.0F;
  return {std::sin(yaw), 0.0F, std::cos(yaw)};
}

[[nodiscard]] auto
share_out_gates(Engine::Core::World& world,
                std::span<const EntityID> companies) -> std::vector<Gate> {
  std::vector<EntityID> on_foot;
  std::vector<Gate> gates;
  for (EntityID const id : companies) {
    auto const* unit = world.try_get<UnitComponent>(id);
    if (unit == nullptr || !world.has<TransformComponent>(id)) {
      continue;
    }
    if (Game::Units::is_flying(unit->spawn_type)) {
      gates.push_back({.half_width = k_flyer_half_width, .companies = {id}});
    } else {
      on_foot.push_back(id);
    }
  }
  std::size_t const rows =
      (on_foot.size() + k_companies_per_gate - 1) / k_companies_per_gate;
  std::vector<Gate> wide(rows);
  for (std::size_t i = 0; i < on_foot.size(); ++i) {
    wide[i % rows].companies.push_back(on_foot[i]);
  }
  // The flyers' gates stand in the middle of the row.
  auto const middle = wide.begin() + static_cast<std::ptrdiff_t>(rows / 2);
  wide.insert(middle, gates.begin(), gates.end());
  return wide;
}

struct Column {
  int files{0};
  float half_depth{k_flyer_half_depth};
};

// The widest ranks that fit through the gate.
[[nodiscard]] auto fall_in(const Engine::Core::Entity& company,
                           const UnitComponent& unit,
                           float half_width) -> Column {
  if (Game::Units::is_flying(unit.spawn_type)) {
    return {};
  }
  float const spacing =
      std::max(0.3F, FormationCombat::resolve_layout_spacing(company));
  float const room = 2.0F * half_width * k_clear_share;
  auto const reach = FormationCombat::layout_reach_for_files(
      company, std::max(1, static_cast<int>(room / spacing)));
  return {.files = reach.files, .half_depth = reach.half_z + reach.body_radius};
}

void take_its_place(Engine::Core::World& world,
                    EntityID id,
                    const PortalArrivalComponent& arrival) {
  auto& transform = *world.try_get<TransformComponent>(id);
  QVector3D const heading = heading_of(arrival.facing);
  transform.position.x = arrival.sill_x + (heading.x() * arrival.past);
  transform.position.z = arrival.sill_z + (heading.z() * arrival.past);
  transform.rotation.y = arrival.facing;
  transform.desired_yaw = arrival.facing;
  transform.has_desired_yaw = false;
  if (auto* movement = world.try_get<MovementComponent>(id)) {
    float const pace = arrival.is_beyond() ? 0.0F : k_march_speed;
    movement->set_manual_velocity(heading.x() * pace, heading.z() * pace);
  }
}

// Opens one gate and puts its companies behind it, one after another.
void open_gate(Engine::Core::World& world,
               const QVector3D& sill,
               float facing,
               const Gate& gate) {
  auto* portal = world.create_entity();
  auto* stands = portal->add_component<TransformComponent>();
  stands->position = {sill.x(), sill.y(), sill.z()};
  stands->rotation.y = facing;
  auto* opening = portal->add_component<DarkPortalComponent>();
  opening->half_width = gate.half_width;

  float next_step = k_first_step;
  for (EntityID const id : gate.companies) {
    auto& unit = *world.try_get<UnitComponent>(id);
    auto const column = fall_in(*world.get_entity(id), unit, gate.half_width);
    auto* arrival = world.emplace<PortalArrivalComponent>(id);
    arrival->sill_x = sill.x();
    arrival->sill_z = sill.z();
    arrival->facing = facing;
    arrival->wait = next_step;
    arrival->half_depth = column.half_depth;
    arrival->past = -column.half_depth;
    arrival->files_outside = unit.formation_files_override;
    unit.formation_files_override = column.files;
    if (!world.has<Engine::Core::ForestCoverComponent>(id)) {
      world.emplace<Engine::Core::ForestCoverComponent>(id);
    }
    world.try_get<Engine::Core::ForestCoverComponent>(id)->concealed = true;
    world.try_get<TransformComponent>(id)->position.y = sill.y();
    take_its_place(world, id, *arrival);
    next_step += ((2.0F * column.half_depth) + k_gap_between_companies) / k_march_speed;
  }
  opening->closes_at = next_step;
}

} // namespace

void march_in_through_portals(Engine::Core::World& world,
                              const PortalSite& site,
                              std::span<const EntityID> companies) {
  auto const gates = share_out_gates(world, companies);
  QVector3D way = site.towards - site.position;
  way.setY(0.0F);
  way = way.lengthSquared() > 1.0e-4F ? way.normalized() : QVector3D(0.0F, 0.0F, 1.0F);
  float const facing =
      std::atan2(way.x(), way.z()) * 180.0F / std::numbers::pi_v<float>;
  QVector3D const along(way.z(), 0.0F, -way.x());

  float row = -k_gap_between_gates;
  for (auto const& gate : gates) {
    row += (2.0F * gate.half_width) + k_gap_between_gates;
  }
  float at = -row * 0.5F;
  for (auto const& gate : gates) {
    QVector3D const wanted = site.position + along * (at + gate.half_width);
    QVector3D const sill =
        Walkability::nearest_standable(
            wanted, BodyProfile{.radius = 1.0F}, k_sill_search, site.position)
            .value_or(wanted);
    open_gate(world, sill, facing, gate);
    at += (2.0F * gate.half_width) + k_gap_between_gates;
  }
}

void DarkPortalSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }
  float const dt = std::max(0.0F, delta_time);

  std::vector<EntityID> out;
  for (auto [id, arrival, unit] :
       world->view<PortalArrivalComponent, UnitComponent>()) {
    if (arrival.is_beyond()) {
      arrival.wait -= dt;
    } else {
      arrival.past += k_march_speed * dt;
    }
    if (unit.health <= 0 || arrival.is_through()) {
      unit.formation_files_override = arrival.files_outside;
      out.push_back(id);
    } else {
      take_its_place(*world, id, arrival);
    }
  }
  for (EntityID const id : out) {
    world->remove<PortalArrivalComponent>(id);
  }

  std::vector<EntityID> gone;
  for (auto [id, portal] : world->view<DarkPortalComponent>()) {
    portal.age += dt;
    if (portal.is_gone()) {
      gone.push_back(id);
    }
  }
  for (EntityID const id : gone) {
    world->emplace<Engine::Core::PendingRemovalComponent>(id);
  }
}

} // namespace Game::Systems
